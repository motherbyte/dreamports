// Tells which of a built game's functions came out different from another build's, and which of them a play ran, so
// prove plays a recording again only when something that recording runs changed (played-before.mjs, #2666).
//
// It works on what wasm-ld writes with --emit-relocs, as wasm-addresses.mjs does: the module still says each place an
// address was filled in, and which name it was for. An edit moves what comes after it, so those places hold other
// numbers in every build. Here each is taken as what it names: a function by its name, a value by its name, its size
// and what it holds as the game starts, with all it points to, and a function's address by where the original has it.
// What's left is the same in two builds only when the compiler made the same code of the function.

import { createHash } from 'node:crypto';
import {
  CODE, DATA, EXPORT, GLOBAL, FUNCTION_SEC, MEMORY, TYPE, CUSTOM, FUNCTION, DATA_SYMBOL, GLOBAL_SYMBOL, SECTION_SYMBOL, FUNCTION_INDEX_LEB, GLOBAL_INDEX_LEB, MEMORY_ADDR_I32, MEMORY_ADDR_LEB,
  MEMORY_ADDR_SLEB, TABLE_INDEX_I32, TABLE_INDEX_SLEB, TYPE_INDEX_LEB, WITH_ADDEND, importsAndExports, leb, parseDataSegments, parseFunctionTypes, parseTypeSlices, reader, sectionsOf, symbolsOf,
} from './wasm-addresses.mjs';

const VALUE_PLACES = new Set([MEMORY_ADDR_LEB, MEMORY_ADDR_SLEB, MEMORY_ADDR_I32]), TABLE_PLACES = new Set([TABLE_INDEX_SLEB, TABLE_INDEX_I32]), FOUR_BYTES = new Set([MEMORY_ADDR_I32, TABLE_INDEX_I32]);
// which table a call through a pointer reads, on a target with several
const TABLE_NUMBER_LEB = 20;

const sha1 = (...parts) => {
  const hash = createHash('sha1');
  for (const part of parts) hash.update(part);
  return hash.digest('hex');
};

// the functions with code of a module, each { from, to }, the bytes of its body
function bodiesOf(bytes, code) {
  const bodies = [], r = reader(bytes, code.from);
  for (let n = r.u32(); n; n--) {
    const size = r.u32();
    bodies.push({ from: r.at, to: r.at + size });
    r.at += size;
  }
  return bodies;
}

// the place in `ranges`, which go up, of the one that holds `at`, or -1
function holding(ranges, at) {
  let low = 0, high = ranges.length - 1;
  while (low <= high) {
    const middle = (low + high) >> 1;
    if (at < ranges[middle].from) high = middle - 1;
    else if (at >= ranges[middle].to) low = middle + 1;
    else return middle;
  }
  return -1;
}

// Shared parser for `--emit-relocs` WebAssembly modules.
function inspectModule(module) {
  const bytes = Uint8Array.from(module), sections = sectionsOf(bytes);
  const { imported, exported } = importsAndExports(bytes, sections), symbols = symbolsOf(bytes, sections, imported);
  const section = id => sections.find(each => each.id === id);
  const types = parseTypeSlices(bytes, section(TYPE)), typeOf = parseFunctionTypes(bytes, section(FUNCTION_SEC));
  const bodies = bodiesOf(bytes, section(CODE));
  for (const symbol of symbols) if (symbol.kind === FUNCTION && !symbol.undefined && symbol.index >= imported.length) bodies[symbol.index - imported.length].name ??= symbol.name;
  const dataSection = section(DATA);
  const segments = parseDataSegments(bytes, dataSection).map(held => ({ from: held.byteOffset, to: held.byteOffset + held.length }));
  const values = symbols.map(symbol => {
    if (symbol.kind !== DATA_SYMBOL || symbol.undefined) return null;
    const segment = segments[symbol.segment], from = (segment?.from ?? 0) + symbol.offset;
    return { ...symbol, ...(segment && symbol.size && from + symbol.size <= segment.to ? { from, to: from + symbol.size } : { from: null, to: null }) };
  });
  const placesIn = { [CODE]: [], [DATA]: [] };
  for (const each of sections) {
    if (each.id !== CUSTOM || !each.name.startsWith('reloc.')) continue;
    const r = reader(bytes, each.content), target = sections[r.u32()];
    if (!placesIn[target?.id]) continue;
    for (let n = r.u32(); n; n--) {
      const type = r.byte(), at = target.from + r.u32(), index = r.u32();
      placesIn[target.id].push({ type, at, index, add: WITH_ADDEND.has(type) ? r.s32() : 0 });
    }
    placesIn[target.id].sort((a, b) => a.at - b.at);
  }
  const between = (places, from, to) => {
    let low = 0, high = places.length;
    while (low < high) {
      const middle = (low + high) >> 1;
      if (places[middle].at < from) low = middle + 1;
      else high = middle;
    }
    const found = [];
    for (; low < places.length && places[low].at < to; low++) found.push(places[low]);
    return found;
  };
  const without = (from, to, places) => {
    const held = bytes.slice(from, to);
    for (const { type, at } of places) held.fill(0, at - from, at - from + (FOUR_BYTES.has(type) ? 4 : 5));
    return held;
  };
  return { bytes, sections, imported, exported, symbols, section, dataSection, segments, types, typeOf, bodies, values, placesIn, between, without };
}

function parseMemoryInfo(bytes, memorySection, dataSection) {
  let initialPages = 0, maxPages = null;
  if (memorySection) {
    const r = reader(bytes, memorySection.from);
    if (r.u32() > 0) {
      const flags = r.byte();
      initialPages = r.u32();
      if (flags & 1) maxPages = r.u32();
    }
  }
  const activeSegments = [];
  if (dataSection) {
    const r = reader(bytes, dataSection.from);
    for (let n = r.u32(); n; n--) {
      const flags = r.u32();
      let offset = null;
      if (flags === 0 || flags === 2) {
        if (flags === 2) r.skip();
        const op = r.byte();
        if (op === 0x41) {
          offset = r.u32();
          if (r.byte() !== 0x0B) {
            while (r.byte() !== 0x0B);
            offset = null;
          }
        } else if (op !== 0x0B) {
          while (r.byte() !== 0x0B);
        }
      }
      const len = r.u32();
      if (flags === 0 && offset !== null) activeSegments.push({ offset, length: len });
      r.at += len;
    }
  }
  return { initialPages, maxPages, activeSegments };
}

function describeSectionRef(info, add) {
  const sec = info.dataSection;
  if (!sec || add < 0) return `section ${add}`;
  return `section ${add} ${sha1(info.bytes.subarray(sec.from, sec.to))}`;
}

/**
 * What a module as wasm-ld wrote it is made of, as { outside, functions }. `functions` are those with code, in its
 * order, each { name, made, address, given }: `name` is its own name, with what tells it from another of the same name
 * in another file; `made` is the same in two builds only when its code is, and all its code names, the functions it
 * calls by their names alone; `address` is codeOf(name), where the original has the function it's the twin of, or null;
 * and `given` is there for one the module gives out, which the page can call. `outside` is the same in two builds only
 * when they give out the same things and start with as much memory. `addressOf(name)` says where the console keeps a
 * value nothing defines. `table` names the function that finds a twin by its address, whose own code lists every
 * twin: it's the same in every build here, as whoever compares two builds compares the addresses.
 */
export function functionsOf(module, { addressOf = () => null, codeOf = () => null, table = null } = {}) {
  const { bytes, imported, exported, symbols, section, types, typeOf, bodies, values, placesIn, between, without } = inspectModule(module);

  // a value's name, with its place among those of the same name when files have one each: none for a constant the
  // compiler made, as a string's, whose name is only a number in its file
  const sameName = new Map();
  values.forEach((value, index) => { if (value) sameName.set(value.name, [...sameName.get(value.name) ?? [], index]); });
  const valueName = index => {
    const { name } = values[index], same = sameName.get(name);
    return name.startsWith('.L') ? '' : same.length > 1 ? `${name} ${same.indexOf(index)} of ${same.length}` : name;
  };
  const functionName = (symbol, named) => (symbol.undefined ? symbol.name : named(symbol.index - imported.length));
  // what a place names. A value is its name and what it holds, which `value` gives
  const placed = ({ type, index, add }, named, value) => {
    if (type === TYPE_INDEX_LEB) return `type ${Buffer.from(types[index]).toString('hex')}`;
    const symbol = symbols[index];
    if (type === FUNCTION_INDEX_LEB) return `calls ${functionName(symbol, named)}`;
    if (TABLE_PLACES.has(type)) return `function ${symbol.name === null || codeOf(symbol.name) === null ? functionName(symbol, named) : codeOf(symbol.name)}`;
    if (VALUE_PLACES.has(type)) return symbol.undefined ? `at ${addressOf(symbol.name) ?? symbol.name} ${add}` : `value ${value(index)} ${add}`;
    if (type === GLOBAL_INDEX_LEB && symbol.kind === GLOBAL_SYMBOL) return `global ${symbol.name}`;
    if (type === TABLE_NUMBER_LEB) return `table ${symbol.name}`;
    throw new Error(`The module fills in an address in a way this can't read (kind ${type}).`);
  };

  // a value with all it holds as the game starts, and all that points to, each value numbered as it's met
  const held = new Map();
  const holds = (start, named) => {
    if (held.has(start)) return held.get(start);
    const order = [start], number = new Map([[start, 0]]), hash = createHash('sha1');
    for (let i = 0; i < order.length; i++) {
      const { size, from, to } = values[order[i]];
      hash.update(`\0${valueName(order[i])}\0${size}\0`);
      if (from === null) continue;
      const places = between(placesIn[DATA], from, to);
      hash.update(without(from, to, places));
      for (const place of places) {
        hash.update(`\0${place.at - from} ${placed(place, named, index => {
          if (!number.has(index)) {
            number.set(index, order.length);
            order.push(index);
          }
          return number.get(index);
        })}`);
      }
    }
    held.set(start, hash.digest('hex'));
    return held.get(start);
  };

  const made = named => bodies.map(({ name, from, to }, at) => {
    if (table !== null && name === table) return 'table';
    const places = between(placesIn[CODE], from, to);
    return sha1(types[typeOf[at]] ?? '', without(from, to, places), ...places.map(place => `\0${place.at - from} ${placed(place, named, index => holds(index, named))}`));
  });
  // functions of the same name, as files have of a header's, are told apart by their code
  const times = new Map();
  for (const { name } of bodies) times.set(name, (times.get(name) ?? 0) + 1);
  const plain = at => bodies[at].name ?? `function ${at}`;
  let names = bodies.map((_, at) => plain(at)), all = null;
  if ([...times.values()].some(count => count > 1)) {
    all = made(plain);
    names = names.map((name, at) => (times.get(name) > 1 ? `${name} ${all[at]}` : name));
    held.clear();
  }
  all = made(at => names[at]);
  const given = new Set(exported.values()), memory = section(MEMORY);
  const outside = createHash('sha1').update(memory ? bytes.subarray(memory.from, memory.to) : '');
  for (const { name, kind } of WebAssembly.Module.exports(new WebAssembly.Module(bytes))) {
    outside.update(`\0${kind} ${name} ${kind === 'function' ? names[exported.get(name) - imported.length] ?? '' : ''}`);
  }
  return {
    outside: outside.digest('hex'),
    functions: names.map((name, at) => ({
      name, made: all[at], address: bodies[at].name ? codeOf(bodies[at].name) : null, ...(given.has(at + imported.length) ? { given: true } : {}),
    })),
  };
}

/**
 * Finished-build marks for every uniquely-named defined function in an `--emit-relocs` WebAssembly module.
 * Each function's 16-hex mark covers its type, body, referenced data, resolved external addresses, called
 * twins' names and original addresses (without following into those twins' bodies), and every reachable
 * non-twin helper transitively. Harmless edits to unused headers or unrelated functions leave the mark intact.
 */
export function twinBuiltMarks(module, { addressOf = () => null, codeOf = () => null, table = null } = {}) {
  const info = inspectModule(module);
  const { imported, symbols, types, typeOf, bodies, values, placesIn, between, without } = info;
  const counts = new Map();
  for (const body of bodies) if (body.name) counts.set(body.name, (counts.get(body.name) ?? 0) + 1);
  const marks = new Map();

  for (let root = 0; root < bodies.length; root++) {
    const rootName = bodies[root].name;
    if (!rootName || counts.get(rootName) !== 1 || (table !== null && rootName === table)) continue;

    const order = [root], fnNumber = new Map([[root, 0]]), hash = createHash('sha1');
    const visitHelper = targetDef => {
      if (targetDef < 0 || targetDef >= bodies.length) return -1;
      if (!fnNumber.has(targetDef)) {
        fnNumber.set(targetDef, order.length);
        order.push(targetDef);
      }
      return fnNumber.get(targetDef);
    };
    const walkData = startIndex => {
      const dataOrder = [startIndex], dataNumber = new Map([[startIndex, 0]]), dHash = createHash('sha1');
      for (let d = 0; d < dataOrder.length; d++) {
        const value = values[dataOrder[d]];
        if (!value) {
          dHash.update('\0missing\0');
          continue;
        }
        const label = value.name.startsWith('.L') ? '' : value.name;
        dHash.update(`\0${label}\0${value.size}\0`);
        if (value.from === null) continue;
        const places = between(placesIn[DATA], value.from, value.to);
        dHash.update(without(value.from, value.to, places));
        for (const place of places) {
          dHash.update(`\0${place.at - value.from} ${describePlace(place, dataIndex => {
            if (!dataNumber.has(dataIndex)) {
              dataNumber.set(dataIndex, dataOrder.length);
              dataOrder.push(dataIndex);
            }
            return dataNumber.get(dataIndex);
          })}`);
        }
      }
      return dHash.digest('hex');
    };
    const describePlace = ({ type, index, add }, onData) => {
      if (type === TYPE_INDEX_LEB) return `type ${Buffer.from(types[index]).toString('hex')}`;
      const symbol = symbols[index];
      if (!symbol) return `unknown ${type}`;
      if (type === FUNCTION_INDEX_LEB) {
        if (symbol.undefined) return `imp ${symbol.name ?? ''}`;
        if (table !== null && symbol.name === table) return 'twin_table';
        const addr = symbol.name === null ? null : codeOf(symbol.name);
        if (addr !== null) return `twin ${symbol.name} ${addr}`;
        return `helper ${visitHelper(symbol.index - imported.length)}`;
      }
      if (TABLE_PLACES.has(type)) {
        if (symbol.kind !== FUNCTION) return `tbl_other ${symbol.name ?? ''}`;
        if (symbol.undefined) return `tfn_imp ${symbol.name ?? ''}`;
        if (table !== null && symbol.name === table) return 'tfn_table';
        const addr = symbol.name === null ? null : codeOf(symbol.name);
        if (addr !== null) return `tfn ${symbol.name} ${addr}`;
        return `thelper ${visitHelper(symbol.index - imported.length)}`;
      }
      if (VALUE_PLACES.has(type)) {
        if (symbol.kind === SECTION_SYMBOL) return describeSectionRef(info, add);
        if (symbol.undefined) return `at ${addressOf(symbol.name) ?? symbol.name} ${add}`;
        return `value ${onData(index)} ${add}`;
      }
      if (type === GLOBAL_INDEX_LEB && symbol.kind === GLOBAL_SYMBOL) return `global ${symbol.name}`;
      if (type === TABLE_NUMBER_LEB) return `table ${symbol.name}`;
      throw new Error(`The module fills in an address in a way this can't read (kind ${type}).`);
    };

    for (let i = 0; i < order.length; i++) {
      const def = order[i], { from, to } = bodies[def];
      const places = between(placesIn[CODE], from, to);
      hash.update(`\0fn ${i}\0`);
      hash.update(types[typeOf[def]] ?? '');
      hash.update('\0');
      hash.update(without(from, to, places));
      for (const place of places) hash.update(`\0${place.at - from} ${describePlace(place, walkData)}`);
    }
    marks.set(rootName, hash.digest('hex').slice(0, 16));
  }
  return marks;
}

function stableModuleView(module, { addressOf = () => null, codeOf = () => null, table = null } = {}) {
  const info = inspectModule(module);
  const { bytes, imported, symbols, section, dataSection, types, typeOf, bodies, values, placesIn, between, without } = info;
  const plain = at => bodies[at].name ?? `function ${at}`;
  const times = new Map();
  for (const { name } of bodies) times.set(name, (times.get(name) ?? 0) + 1);
  const held = new Map();
  const describe = ({ type, index, add }, named, onData) => {
    if (type === TYPE_INDEX_LEB) return `type ${Buffer.from(types[index]).toString('hex')}`;
    const symbol = symbols[index];
    if (!symbol) return `unknown ${type}`;
    if (type === FUNCTION_INDEX_LEB) return `calls ${symbol.undefined ? symbol.name : named(symbol.index - imported.length)}`;
    if (TABLE_PLACES.has(type)) {
      const addr = symbol.name === null ? null : codeOf(symbol.name);
      return `function ${addr !== null ? addr : symbol.undefined ? symbol.name : named(symbol.index - imported.length)}`;
    }
    if (VALUE_PLACES.has(type)) {
      if (symbol.kind === SECTION_SYMBOL) return describeSectionRef(info, add);
      return symbol.undefined ? `at ${addressOf(symbol.name) ?? symbol.name} ${add}` : `value ${onData(index)} ${add}`;
    }
    if (type === GLOBAL_INDEX_LEB && symbol.kind === GLOBAL_SYMBOL) return `global ${symbol.name}`;
    if (type === TABLE_NUMBER_LEB) return `table ${symbol.name}`;
    throw new Error(`The module fills in an address in a way this can't read (kind ${type}).`);
  };
  const holds = (start, named) => {
    if (held.has(start)) return held.get(start);
    const order = [start], number = new Map([[start, 0]]), hash = createHash('sha1');
    for (let i = 0; i < order.length; i++) {
      const value = values[order[i]];
      if (!value) {
        hash.update('\0missing\0');
        continue;
      }
      hash.update(`\0${value.name.startsWith('.L') ? '' : value.name}\0${value.size}\0`);
      if (value.from === null) continue;
      const places = between(placesIn[DATA], value.from, value.to);
      hash.update(without(value.from, value.to, places));
      for (const place of places) {
        hash.update(`\0${place.at - value.from} ${describe(place, named, idx => {
          if (!number.has(idx)) {
            number.set(idx, order.length);
            order.push(idx);
          }
          return number.get(idx);
        })}`);
      }
    }
    const digest = hash.digest('hex');
    held.set(start, digest);
    return digest;
  };
  const makeFunctions = named => bodies.map(({ name, from, to }, at) => {
    if (table !== null && name === table) return 'table';
    const places = between(placesIn[CODE], from, to);
    return sha1(types[typeOf[at]] ?? '', without(from, to, places), ...places.map(place => `\0${place.at - from} ${describe(place, named, idx => holds(idx, named))}`));
  });
  let names = bodies.map((_, at) => plain(at));
  if ([...times.values()].some(count => count > 1)) {
    const first = makeFunctions(plain);
    names = names.map((name, at) => (times.get(name) > 1 ? `${name} ${first[at]}` : name));
    held.clear();
  }
  const fnHashes = makeFunctions(at => names[at]);
  const functions = bodies.map((body, at) => ({
    rawName: body.name ?? null,
    name: names[at],
    made: fnHashes[at],
    address: body.name ? codeOf(body.name) : null,
  }));
  const data = [];
  for (let i = 0; i < values.length; i++) {
    const value = values[i];
    if (!value || value.name.startsWith('.L')) continue;
    data.push(`${value.name}\0${value.size}\0${holds(i, at => names[at])}`);
  }
  return { functions, data, memory: parseMemoryInfo(bytes, section(MEMORY), dataSection) };
}

function multisetCounts(items) {
  const counts = new Map();
  for (const item of items) counts.set(item, (counts.get(item) ?? 0) + 1);
  return counts;
}

/**
 * Compares two `--emit-relocs` WebAssembly builds of a game (before and after a step that only adds new proven twins):
 * every old function and named piece of data must stay identical, no address may gain a new owner, and memory must stay
 * within its limits.
 */
export function compareBuilds(beforeModule, afterModule, { addressOfBefore = () => null, codeOfBefore = () => null, addressOfAfter = () => null, codeOfAfter = () => null, table = null } = {}) {
  const before = stableModuleView(beforeModule, { addressOf: addressOfBefore, codeOf: codeOfBefore, table });
  const after = stableModuleView(afterModule, { addressOf: addressOfAfter, codeOf: codeOfAfter, table });
  const problems = [];

  // 1. Every old function (except the twin dispatch table) is still present with the same compiled hash.
  const afterFnCounts = multisetCounts(after.functions.filter(f => f.rawName !== table || table === null).map(f => `${f.name}\0${f.made}`));
  const afterByName = new Map();
  for (const f of after.functions) if (f.rawName !== table || table === null) afterByName.set(f.name, [...afterByName.get(f.name) ?? [], f]);
  for (const f of before.functions) {
    if (table !== null && f.rawName === table) continue;
    const key = `${f.name}\0${f.made}`;
    const left = afterFnCounts.get(key) ?? 0;
    if (left > 0) afterFnCounts.set(key, left - 1);
    else problems.push(afterByName.has(f.name) ? `Function ${f.name} compiled differently than on main.` : `Function ${f.name} is missing compared to main.`);
  }

  // 2. Every old named piece of data is still present with the same size and initialized contents.
  const afterDataCounts = multisetCounts(after.data);
  for (const entry of before.data) {
    const left = afterDataCounts.get(entry) ?? 0;
    if (left > 0) afterDataCounts.set(entry, left - 1);
    else problems.push(`Data ${entry.slice(0, entry.indexOf('\0'))} changed or is missing compared to main.`);
  }

  // 3. No address changed owner, disappeared, or gained a conflicting owner.
  const ownersOf = list => {
    const owners = new Map();
    for (const f of list) {
      if (f.address === null || f.rawName === null) continue;
      if (!owners.has(f.address)) owners.set(f.address, new Set());
      owners.get(f.address).add(f.rawName);
    }
    return owners;
  };
  const beforeOwners = ownersOf(before.functions), afterOwners = ownersOf(after.functions);
  const beforeAddrOf = new Map();
  for (const f of before.functions) if (f.address !== null && f.rawName !== null) beforeAddrOf.set(f.rawName, f.address);
  for (const [name, addr] of beforeAddrOf) {
    if (!afterOwners.get(addr)?.has(name)) problems.push(`Function ${name} no longer owns 0x${addr.toString(16).toUpperCase()}.`);
  }
  for (const [addr, names] of afterOwners) {
    if (beforeOwners.has(addr)) {
      const old = beforeOwners.get(addr);
      for (const name of names) if (!old.has(name)) problems.push(`Address 0x${addr.toString(16).toUpperCase()} has a new owner, ${name}.`);
    } else if (names.size > 1) {
      problems.push(`Address 0x${addr.toString(16).toUpperCase()} is claimed by more than one function: ${[...names].sort().join(', ')}.`);
    }
  }

  // 4. Memory stays within its limits.
  const { initialPages, maxPages, activeSegments } = after.memory;
  if (maxPages !== null && initialPages > maxPages) problems.push(`Initial memory (${initialPages} pages) exceeds module limit (${maxPages} pages).`);
  if (before.memory.maxPages !== null && initialPages > before.memory.maxPages) problems.push(`Initial memory (${initialPages} pages) exceeds main's limit (${before.memory.maxPages} pages).`);
  const limitBytes = initialPages * 65536;
  for (const seg of activeSegments) {
    if (seg.offset + seg.length > limitBytes) problems.push(`Data segment at ${seg.offset} (${seg.length} bytes) exceeds initial memory (${limitBytes} bytes).`);
  }

  return { ok: problems.length === 0, problems };
}

/**
 * A module that plays the same and also says which of its functions ran: each function with code sets a global of its
 * own as it starts, given out as ran0, ran1 and on, in the module's order, which is functionsOf's.
 */
export function markedModule(module) {
  const bytes = Uint8Array.from(module), sections = sectionsOf(bytes), { globals } = importsAndExports(bytes, sections);
  const code = sections.find(each => each.id === CODE), bodies = bodiesOf(bytes, code);
  const held = sections.find(each => each.id === GLOBAL), given = sections.find(each => each.id === EXPORT);
  if (!held || !given) throw new Error('The module has no globals or gives nothing out, so nothing can say which of its functions ran.');
  // a list's length, and where its first thing starts
  const listed = each => {
    const r = reader(bytes, each.from), count = r.u32();
    return { count, at: r.at };
  };
  const own = listed(held), out = listed(given), first = globals + own.count;
  const text = new TextEncoder(), parts = [bytes.subarray(0, 8)];
  const write = (id, pieces) => parts.push(Uint8Array.from([id, ...leb(pieces.reduce((sum, piece) => sum + piece.length, 0))]), ...pieces);
  for (const each of sections) {
    // what only a linker reads, whose places the marks would move
    if (each.id === CUSTOM && (each.name === 'linking' || each.name.startsWith('reloc.'))) continue;
    if (each === held) {
      // a number that starts at 0 and can change
      write(GLOBAL, [Uint8Array.from(leb(own.count + bodies.length)), bytes.subarray(own.at, each.to), ...bodies.map(() => Uint8Array.of(0x7F, 1, 0x41, 0, 0x0B))]);
    } else if (each === given) {
      write(EXPORT, [Uint8Array.from(leb(out.count + bodies.length)), bytes.subarray(out.at, each.to), ...bodies.map((_, at) => {
        const name = text.encode(`ran${at}`);
        return Uint8Array.from([...leb(name.length), ...name, 3, ...leb(first + at)]);
      })]);
    } else if (each === code) {
      write(CODE, [Uint8Array.from(leb(bodies.length)), ...bodies.flatMap(({ from, to }, at) => {
        // after what it says of its locals
        const r = reader(bytes, from);
        for (let n = r.u32(); n; n--) {
          r.skip();
          r.byte();
        }
        const mark = Uint8Array.from([0x41, 1, 0x24, ...leb(first + at)]);
        return [Uint8Array.from(leb(to - from + mark.length)), bytes.subarray(from, r.at), mark, bytes.subarray(r.at, to)];
      })]);
    } else {
      parts.push(bytes.subarray(each.start, each.to));
    }
  }
  return Buffer.concat(parts);
}

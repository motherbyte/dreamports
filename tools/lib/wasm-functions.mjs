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
  CODE, DATA, EXPORT, GLOBAL, FUNCTION_SEC, MEMORY, TYPE, CUSTOM, FUNCTION, DATA_SYMBOL, GLOBAL_SYMBOL, FUNCTION_INDEX_LEB, GLOBAL_INDEX_LEB, MEMORY_ADDR_I32, MEMORY_ADDR_LEB,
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
  const bytes = Uint8Array.from(module), sections = sectionsOf(bytes);
  const { imported, exported } = importsAndExports(bytes, sections), symbols = symbolsOf(bytes, sections, imported);
  const section = id => sections.find(each => each.id === id);
  const types = parseTypeSlices(bytes, section(TYPE)), typeOf = parseFunctionTypes(bytes, section(FUNCTION_SEC));
  const bodies = bodiesOf(bytes, section(CODE));
  for (const symbol of symbols) if (symbol.kind === FUNCTION && !symbol.undefined && symbol.index >= imported.length) bodies[symbol.index - imported.length].name ??= symbol.name;

  // where the values are, each { from, to } among the module's bytes, or with no bytes for one that starts as zeros
  const segments = parseDataSegments(bytes, section(DATA)).map(held => ({ from: held.byteOffset, to: held.byteOffset + held.length }));
  const values = symbols.map(symbol => {
    if (symbol.kind !== DATA_SYMBOL || symbol.undefined) return null;
    const segment = segments[symbol.segment], from = (segment?.from ?? 0) + symbol.offset;
    return { ...symbol, ...(segment && symbol.size && from + symbol.size <= segment.to ? { from, to: from + symbol.size } : { from: null, to: null }) };
  });

  // every place an address was filled in, in the module's order, among the code's and among the data's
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
  // those between two bytes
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
  // some bytes with every address among them taken out
  const without = (from, to, places) => {
    const held = bytes.slice(from, to);
    for (const { type, at } of places) held.fill(0, at - from, at - from + (FOUR_BYTES.has(type) ? 4 : 5));
    return held;
  };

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

// Structs made up for the function check (twin.mjs), laid out as the version's C has them. A function that follows a
// pointer to a struct reads the struct where it points, and where the game kept no such struct there, as where a list
// of the game's things is empty and its pointers are 0, a call that follows one leaves for what a twin can't follow and
// can't be compared: whatever paths need such a struct are left out. The version's own C says which values are pointers
// to which structs and how each struct is laid out, as the console's compiler lays it out: agbcc's debugging records of
// the file, read by stack-map.mjs, never anything of the game's. So when a call leaves through a pointer the C says
// points to a struct, the check calls again from the same memory, a few times, each time with a struct of that kind
// made up for it in a stretch of the work memory that holds nothing. A struct is made up as one the game keeps of that
// kind in the memory, where a pointer of the C points to one, with one to three of its values made up, or else with
// each value made up, as a value its type can hold, and a pointer in it to another struct one more made up the same
// way, so the call can go on through it. A call the game never makes is a fair input for the same memory
// (docs/STANDARD.md): the original and the twin are given the same struct. A pointer the game keeps to one of its own
// tables in the cartridge leads only to what that table has, which no change to the work memory varies, so a call that
// read one is made again with the table made up in the work memory, as the cartridge's own with a few of its values
// made up, and its lists of numbers or pointers made up too (#1759). A pointer in a struct made up points now and then
// into a struct made up for the same call, the one being made among them, to a value of what it points to, as C allows
// a pointer to any value of its kind, so a call whose copy writes over the struct it copies for is had too (#1767).
// A number far into one of such a table's lists, as a tile's slope by the tile's number, is past any list made up, so
// half the time the table stays as the cartridge has it but for one list the call read: that one's pointer is moved so
// the stretch the call read falls in the work memory, as the cartridge has it, with what the call read of it made up (#2521).

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { basename, dirname } from 'node:path';
import { inOwnFolder } from '../lib/own-build.mjs';
import { compilerPath } from './agbcc.mjs';
import { preprocess } from './match.mjs';
import { typesOf } from './stack-map.mjs';
import { inImage } from './twin-memory.mjs';

// the work memory a made-up struct can go in: the 256 KB at 0x02000000, and the 32 KB at 0x03000000 below the stack
const ROOM = [{ from: 0x02000000, to: 0x02040000 }, { from: 0x03000000, to: 0x03007000 }];
// how much of a stretch with nothing in it a call's made-up structs share, and how deep a struct made up for a pointer
// in one made up goes
const STRETCH = 0x400, DEPTH = 3;
// how far past its start a declared array of no length is taken to go, at most, when no other value of the C is after it
const UNSAID = 0x400;
// how many values a pointer the C says leads to values that aren't a struct, as to a list of numbers or of pointers, is
// made up to lead to: as many as the small numbers the check makes up, 0 to 16, can count into, as an index does
const ITEMS = 17;
// where the cartridge is, whose structs no change to the work memory can vary
const CARTRIDGE = { from: 0x08000000, to: 0x0E000000 };
// how many structs in the work memory a call's reads led to are looked in for more pointers, at most
const INSIDE = 64;
// one pointer in how many of a struct made up, of those that a value in a struct made up for the same call could be
// pointed to by, points to one (#1767)
const WITHIN = 8;
// how many bytes of a list are copied to each side of the number made up in it, and how far past where a list starts a
// number the call read is taken for one of its own (#2521)
const AROUND = 16, REACH = 0x40000;
// what `work` gives, worked out the first time it's asked for
const once = work => {
  let done = null;
  return () => (done ??= work());
};
// `bytes` written from `at` on, where a word starts, as changes a word at a time and a byte at a time for what's left
const copied = (bytes, at, changes) => {
  const words = bytes.length & ~3;
  for (let i = 0; i < words; i += 4) changes.push([at + i, 4, bytes.readUInt32LE(i)]);
  for (let i = words; i < bytes.length; i++) changes.push([at + i, 1, bytes[i]]);
};
const read = (bytes, at, size) => (size === 1 ? bytes[at] : size === 2 ? bytes.readUInt16LE(at) : bytes.readUInt32LE(at));

/** The version's types in `file`'s C, as agbcc lays them out ({ values, structs }, stack-map.mjs typesOf), or { error }.
 *  `root` and `includes` are as the version's build has them, `compiler` { name, flags } and `work` where its files go. */
export async function typesOfFile({ file, root, includes, compiler, work, files = null }) {
  mkdirSync(dirname(work), { recursive: true });
  let preprocessed;
  try {
    preprocessed = await preprocess(file, root, includes, { lines: true, files });
  } catch (error) {
    return { error: error.message };
  }
  // the compiler leaves a value the file declares and never uses out of its records, as a table's pointer that only a
  // function the file calls reads, so each pointer to a struct its headers declare is used once, after its own code (#2521)
  const declared = [...new Set([...preprocessed.toString('latin1').matchAll(/^extern\s+(?:const\s+)?struct\s+\w+\s*\*\s*(?:const\s+)?(\w+)\s*;/gm)].map(([, name]) => name))];
  const input = Buffer.concat([Buffer.from(preprocessed), Buffer.from(`\n${declared.map((name, i) => `const void *dp_declared_${i}(void) { return (const void *)&${name}; }`).join('\n')}\n`)]);
  const key = createHash('sha1').update(JSON.stringify([compiler.name, compiler.flags])).update(input).digest('hex');
  const cacheFile = `${work}.types.json`;
  if (existsSync(cacheFile)) {
    try {
      const cached = JSON.parse(readFileSync(cacheFile, 'utf8'));
      if (cached?.key === key && Array.isArray(cached.values) && Array.isArray(cached.structs)) {
        return { values: new Map(cached.values), structs: new Map(cached.structs) };
      }
    } catch {}
  }
  const records = await inOwnFolder(work, own => {
    writeFileSync(`${own}.i`, input);
    const cc = spawnSync(compilerPath(compiler.name), [...compiler.flags, '-g', '-fhex-asm', '-o', `${own}.s`, `${own}.i`], { encoding: 'utf8' });
    return cc.error || cc.status !== 0 ? null : readFileSync(`${own}.s`, 'utf8');
  });
  if (records === null) return { error: `${compiler.name} didn't build ${basename(file)} with its debugging records.` };
  const parsed = typesOf(records);
  try {
    writeFileSync(cacheFile, JSON.stringify({ key, values: [...parsed.values], structs: [...parsed.structs] }));
  } catch {}
  return parsed;
}

/**
 * What makes structs up for one file's calls: `types` as typesOfFile gives them and `addressOf(name)` where the console
 * keeps a value of the C, or null. Answers null when no value of the file is in the work memory, or { leftThrough,
 * makeUp }, below.
 */
export function shapesOf(types, addressOf) {
  const whole = type => (type && (type.kind === 'struct' || type.kind === 'union') && type.size === null && type.name ? types.structs.get(type.name) ?? type : type);
  const sizeOf = type => {
    type = whole(type);
    if (!type) return null;
    if (type.kind === 'pointer') return 4;
    if (type.kind === 'array') {
      const each = sizeOf(type.of);
      return each === null || type.count === null ? null : each * type.count;
    }
    return type.size ?? null;
  };
  // the struct a pointer points to, when it is one with a size
  const structOf = pointer => {
    const to = whole(pointer?.to);
    return to && (to.kind === 'struct' || to.kind === 'union') && to.size > 0 ? to : null;
  };
  // what a pointer that doesn't point to a struct leads to, made up: as many values of what it points to as ITEMS says,
  // when that has a size, as a number or a pointer has, as an array of them laid out one after another; or null
  const itemsOf = pointer => {
    const to = whole(pointer?.to);
    if (!to || structOf(pointer) || !['base', 'enum', 'pointer', 'array'].includes(to.kind)) return null;
    const each = sizeOf(to);
    return each ? { kind: 'array', of: to, count: ITEMS, size: each * ITEMS } : null;
  };
  // the pointer a value of `type` has `offset` bytes in, or null
  const pointerIn = (type, offset) => {
    type = whole(type);
    if (!type) return null;
    if (type.kind === 'pointer') return offset === 0 ? type : null;
    if (type.kind === 'array') {
      const each = sizeOf(type.of);
      if (!each || (type.count !== null && offset >= each * type.count)) return null;
      return pointerIn(type.of, offset % each);
    }
    if (type.kind !== 'struct' && type.kind !== 'union') return null;
    for (const field of type.fields) {
      const size = sizeOf(field.type);
      if (field.bits || size === null || offset < field.offset || offset >= field.offset + size) continue;
      const found = pointerIn(field.type, offset - field.offset);
      if (found) return found;
    }
    return null;
  };

  // each value of the C in the work memory, where it is and how long: a declared array of no length up to the next
  const placed = [...types.values].map(([name, type]) => ({ at: addressOf(name), type }))
    .filter(({ at }) => typeof at === 'number' && ROOM.some(room => at >= room.from && at < room.to))
    .sort((a, b) => a.at - b.at);
  if (!placed.length) return null;
  const regions = placed.map(({ at, type }, i) => ({ at, type, size: sizeOf(type) ?? Math.min(UNSAID, (placed[i + 1]?.at ?? at + UNSAID) - at) }));

  // every pointer to a struct in a value of `type` at `at`, as { address, to }, an array of no length as long as `size`
  const slotsIn = (type, at, size, found = []) => {
    type = whole(type);
    if (!type || found.length > 4096) return found;
    if (type.kind === 'pointer') {
      const to = structOf(type);
      if (to) found.push({ address: at, to });
    } else if (type.kind === 'array') {
      const each = sizeOf(type.of);
      for (let n = 0; each && n < (type.count ?? Math.floor(size / each)); n++) slotsIn(type.of, at + n * each, each, found);
    } else if (type.kind === 'struct') for (const field of type.fields) if (!field.bits) slotsIn(field.type, at + field.offset, sizeOf(field.type) ?? 0, found);
    return found;
  };
  // each value a struct of `type` is made of, a field or an element of a field, as { offset, size, type }, and each
  // bit-field's storage once, typed as an unsigned number of its size
  const leavesOf = (type, offset = 0, found = []) => {
    type = whole(type);
    if (!type) return found;
    if (type.kind === 'base' || type.kind === 'enum') {
      for (let n = 0; n < (type.size === 8 ? 2 : 1); n++) if ([1, 2, 4, 8].includes(type.size)) found.push({ offset: offset + 4 * n, size: Math.min(type.size, 4), type });
    } else if (type.kind === 'pointer') found.push({ offset, size: 4, type });
    else if (type.kind === 'array') {
      const each = sizeOf(type.of);
      for (let n = 0; each && n < (type.count ?? 0); n++) leavesOf(type.of, offset + n * each, found);
    } else if (type.kind === 'struct') {
      for (const field of type.fields) {
        if (!field.bits) leavesOf(field.type, offset + field.offset, found);
        else if ([1, 2, 4].includes(field.size) && !found.some(leaf => leaf.offset === offset + field.offset)) found.push({ offset: offset + field.offset, size: field.size, type: { kind: 'base', size: field.size, signed: false }, bits: true });
      }
    } else if (type.kind === 'union' && type.fields.length) leavesOf(type.fields[0].type, offset + type.fields[0].offset, found);
    return found;
  };

  // A stretch of the work memory `bytes` long with nothing in it in `image`, none of whose words are in `avoid`, from
  // the top of each memory down, so far from where the game keeps most: its address, or null.
  const freeIn = (image, bytes, avoid) => {
    for (const { from, to } of ROOM) {
      let run = 0;
      for (let address = to - 4; address >= from; address -= 4) {
        run = image.readUInt32LE(inImage(address)) === 0 && !avoid.has(address) ? run + 4 : 0;
        if (run >= bytes) return address;
      }
    }
    return null;
  };

  // the structs of `to`'s kind the game keeps in `image`, where a pointer of the C's values points to one
  const keptIn = (to, image) => {
    const found = new Set();
    for (const region of regions) {
      for (const slot of slotsIn(region.type, region.at, region.size)) {
        if (whole(slot.to) !== to || inImage(slot.address) < 0) continue;
        const value = image.readUInt32LE(inImage(slot.address));
        if (inImage(value) >= 0 && inImage(value + to.size - 1) >= 0 && value % 2 === 0) found.add(value);
      }
    }
    return [...found];
  };

  // the same struct or union, as two types read from the C may each be
  const sameStruct = (a, b) => a === b || (a.kind === b.kind && a.name !== null && a.name === b.name && a.size === b.size);
  // The addresses a pointer of `type` may hold in the structs made up for a call, `structs`, each { at, to, leaves }:
  // of each value in them of what it points to, a number of that size or a pointer, as C allows, though not a
  // bit-field's, whose address C doesn't take; or of each struct of the kind it points to (#1767)
  const withinOf = (type, structs) => {
    const to = whole(type.to);
    if (!to) return [];
    if (to.kind === 'struct' || to.kind === 'union') return structs.filter(each => sameStruct(whole(each.to), to)).map(each => each.at);
    if (to.kind !== 'pointer' && ((to.kind !== 'base' && to.kind !== 'enum') || ![1, 2, 4].includes(to.size))) return [];
    const fits = leaf => !leaf.bits && (to.kind === 'pointer' ? leaf.type.kind === 'pointer' : leaf.type.kind !== 'pointer' && leaf.type.size === to.size);
    return structs.flatMap(each => each.leaves.filter(fits).map(leaf => each.at + leaf.offset));
  };

  // A struct of `to`'s kind at `at`: as one the game keeps, when `image` has one, or as `held` reads one, the struct
  // in the cartridge the pointer held, with one to three of its values made up, or else each value made up, as
  // `choose` makes them up (`code` the functions' addresses), and a pointer to a struct another struct made up the
  // same way most times, in the room `take(bytes)` gives. With `lists`, for a struct made up in place of one of the
  // cartridge's, whose lists no change to the work memory varies either, a pointer to values that aren't a struct
  // leads most times to as many of them made up too; elsewhere it's a number, as a list in the work memory as short as
  // that has a copy through it run past its end. A pointer made up points now and then to a value of what it points
  // to in a struct made up for the same call, as `structs` has each, this one among them. Its changes, as [address,
  // bytes, value].
  const makeUp = (to, at, depth, image, take, choose, code, changes = [], held = null, lists = false, structs = []) => {
    const leaves = leavesOf(to), kept = held ? [] : keptIn(to, image);
    structs.push({ at, to, leaves });
    const fromImage = base => (offset, bytes) => read(image, inImage(base + offset), bytes);
    const model = held ? (choose.below(4) ? held : null) : kept.length && choose.below(4) ? fromImage(choose.from(kept)) : null;
    const made = new Set();
    if (model !== null) for (let n = 1 + choose.below(3); n; n--) made.add(choose.below(leaves.length));
    leaves.forEach((leaf, i) => {
      const address = at + leaf.offset;
      if (model !== null && !made.has(i)) {
        changes.push([address, leaf.size, model(leaf.offset, leaf.size)]);
        return;
      }
      if (leaf.type.kind !== 'pointer') {
        changes.push([address, leaf.size, choose.value({ bits: leaf.size * 8, signed: leaf.type.signed === true }, code)]);
        return;
      }
      // now and then into a struct made up for the call, as a copy through it can write over that struct (#1767)
      const within = withinOf(leaf.type, structs);
      if (within.length && !choose.below(WITHIN)) {
        changes.push([address, 4, choose.from(within)]);
        return;
      }
      const inner = structOf(leaf.type) ?? (lists ? itemsOf(leaf.type) : null), room = inner && depth < DEPTH && choose.below(4) ? take(inner.size) : null;
      if (room !== null) makeUp(inner, room, depth + 1, image, take, choose, code, changes, null, lists, structs);
      changes.push([address, 4, room ?? choose.value({ bits: 32, signed: false, pointer: true }, code)]);
    });
    return changes;
  };

  // the C's own values' pointers to structs, by their addresses
  const pointersOfValues = () => {
    const found = new Map();
    for (const region of regions) for (const slot of slotsIn(region.type, region.at, region.size)) if (!found.has(slot.address)) found.set(slot.address, slot.to);
    return found;
  };
  let pointers = null;
  // the lists of numbers a struct of `to`'s kind at `held` in the cartridge points to that the call read, each with
  // what it read of it, as [address, bytes, wants]: each read is the list's that starts nearest before it, and `wants`
  // are the numbers the call compared one like it with, by `pairs` (#2521)
  const listsOf = (to, held, tableReads, cartridge, pairs) => {
    if (!tableReads.length || cartridge?.(held, to.size).length !== to.size) return [];
    const lists = leavesOf(to).filter(leaf => itemsOf(leaf.type)).map(leaf => ({ offset: leaf.offset, at: read(cartridge(held + leaf.offset, 4), 0, 4), reads: [] }))
      .filter(list => list.at >= CARTRIDGE.from && list.at < CARTRIDGE.to);
    for (const [address, bytes] of tableReads) {
      // the struct's own values aren't a list's
      if (address >= held && address < held + to.size) continue;
      const list = lists.reduce((best, each) => (each.at <= address && address - each.at < REACH && (!best || each.at > best.at) ? each : best), null);
      if (!list || list.reads.some(([at]) => at === address)) continue;
      const value = read(cartridge(address, bytes), 0, bytes);
      list.reads.push([address, bytes, pairs.flatMap(([a, b]) => (a === value ? [b] : b === value ? [a] : []))]);
    }
    return lists.filter(list => list.reads.length);
  };
  // The cartridge's struct `slot` holds, copied to the work memory with one list the call read moved there too, for the
  // stretch around a number the call read of it: that number made up, half the time as one the call compared it with,
  // and half of the others it read there. The list's pointer goes as far before the stretch as the number was into the
  // list, so the code reads it by the same number.
  // Its changes, as makeUp gives them, or null with no room (#2521).
  const moved = (slot, { image, avoid, choose, code, cartridge }) => {
    const list = choose.from(slot.lists()), [picked, size] = choose.from(list.reads);
    const from = Math.max(list.at & ~3, (picked - AROUND) & ~3), length = ((picked + size + AROUND + 3) & ~3) - from;
    const stretch = cartridge(from, length), struct = cartridge(slot.held, slot.to.size), room = (slot.to.size + 3) & ~3;
    const at = stretch.length === length && struct.length === slot.to.size ? freeIn(image, room + length, avoid) : null;
    // a pointer below 0 is none
    if (at === null || at + room - (from - list.at) < 0) return null;
    const changes = [[slot.address, 4, at]];
    copied(struct, at, changes);
    changes.push([at + list.offset, 4, at + room - (from - list.at)]);
    copied(stretch, at + room, changes);
    for (const [address, bytes, wants] of list.reads) {
      if (address < from || address + bytes > from + length || (address !== picked && choose.below(2))) continue;
      const value = wants.length && choose.below(2) ? choose.from(wants) : choose.value({ bits: bytes * 8, signed: false }, code);
      changes.push([at + room + address - from, bytes, (value & (bytes === 4 ? 0xFFFFFFFF : (1 << bytes * 8) - 1)) >>> 0]);
    }
    return changes;
  };
  return {
    /**
     * For a call that left for `leftFor`, which a twin can't follow, after it read `reads` ([address, bytes]) from
     * `image`, the memory it started from with what was changed for it: the pointer it left through, when it read one
     * the C says points to a struct and then left for an address within that struct's length past it, as
     * { address, to }, or null.
     */
    leftThrough({ reads, image, leftFor }) {
      const known = [...regions];
      let left = null;
      for (const [address, bytes] of reads) {
        if (bytes !== 4 || address & 3 || inImage(address) < 0) continue;
        const region = known.findLast(each => address >= each.at && address < each.at + each.size);
        const to = region ? structOf(pointerIn(region.type, address - region.at)) : null;
        if (!to) continue;
        const value = image.readUInt32LE(inImage(address));
        if ((leftFor - value) >>> 0 < to.size) left = { address, to };
        // a struct it points to in the memory is one the call can go on through, with its own pointers
        else if (inImage(value) >= 0 && inImage(value + to.size - 1) >= 0) known.push({ at: value, type: to, size: to.size });
      }
      return left;
    },

    /**
     * For a call that came back, after it read `reads` ([address, bytes]) from `image`, the memory it started from with
     * what was changed for it: each pointer it read that the C says points to a struct and that held an address in the
     * cartridge, as a pointer to one of the game's own tables does, which no change to the work memory can vary, as
     * { address, to, held }. With `tableReads`, what it read of the cartridge ([address, bytes]), read with
     * `cartridge(address, bytes)`, each also has `lists`, which gives, worked out only once asked for,
     * its struct's pointers to numbers the call read through, as
     * { offset, at, reads }: where in the struct, where the list is, and what the call read of it, with the numbers it
     * compared each with, by its `pairs` of numbers compared (#2521).
     */
    readThrough({ reads, image, tableReads = [], cartridge = null, pairs = [] }) {
      // the C's own values' pointers to structs by their addresses, found once, and the structs in the work memory
      // the call's reads led to so far, which a few calls read many of: what a call reads is looked up in them alone
      if (!pointers) pointers = pointersOfValues();
      const inside = [], found = [];
      for (const [address, bytes] of reads) {
        if (bytes !== 4 || address & 3 || inImage(address) < 0) continue;
        let to = pointers.get(address);
        if (!to) {
          const struct = inside.findLast(each => address >= each.at && address < each.at + each.size);
          to = struct ? structOf(pointerIn(struct.type, address - struct.at)) : null;
        }
        if (!to) continue;
        const value = image.readUInt32LE(inImage(address));
        if (inImage(value) >= 0 && inImage(value + to.size - 1) >= 0) {
          if (inside.length < INSIDE) inside.push({ at: value, type: to, size: to.size });
        } else if (value >= CARTRIDGE.from && value + to.size <= CARTRIDGE.to && !found.some(slot => slot.address === address)) found.push({ address, to, held: value, lists: once(() => listsOf(to, value, tableReads, cartridge, pairs)) });
      }
      return found;
    },

    /**
     * For a call that came back, after it read `reads` ([address, bytes]) from `image`, the memory it started from with
     * what was changed for it: each pointer it read in a struct in the work memory its reads led to, which the C says
     * points to a number or a pointer, with the addresses in that same struct it could point to instead, each of a
     * value of what it points to that it doesn't point to now, as { address, targets } (#1767). As C allows, and a
     * copy through it then writes over the struct it's in, as a background's map copied over its own count of rows.
     */
    pointsInto({ reads, image }) {
      if (!pointers) pointers = pointersOfValues();
      const inside = [], found = [];
      for (const [address, bytes] of reads) {
        if (bytes !== 4 || address & 3 || inImage(address) < 0) continue;
        const struct = inside.findLast(each => address >= each.at && address < each.at + each.to.size);
        const pointer = pointers.has(address) ? { to: pointers.get(address) } : struct ? pointerIn(struct.to, address - struct.at) : null;
        if (!pointer) continue;
        const value = image.readUInt32LE(inImage(address)), to = structOf(pointer);
        // a pointer to a struct leads on to it, and one to a number or a pointer in such a struct is a way in
        if (to) {
          if (inside.length < INSIDE && inImage(value) >= 0 && inImage(value + to.size - 1) >= 0 && !inside.some(each => each.at === value)) inside.push({ at: value, to, leaves: leavesOf(to) });
        } else if (struct && !found.some(slot => slot.address === address)) found.push({ address, pointer, value, struct });
      }
      return found.map(({ address, pointer, value, struct }) => ({ address, targets: withinOf(pointer, [struct]).filter(target => target !== value) })).filter(slot => slot.targets.length);
    },

    /**
     * A struct made up for `slot`, in `image`, the memory a call starts from with what was changed for it: in a
     * stretch of the work memory that holds nothing and none of whose words are in `avoid` (a Set), with each value as
     * makeUp above makes it up, from the struct in the cartridge the slot held, read with `cartridge(address, bytes)`,
     * when readThrough found it; or half the time, where the call read its lists, that struct with one
     * of them moved (#2521). Its changes, the pointer's first, as [address, bytes, value], or null with no room, as for a struct longer than a stretch.
     */
    makeUp(slot, { image, avoid = new Set(), choose, code, cartridge = null }) {
      const far = cartridge && slot.lists?.().length && choose.below(2) ? moved(slot, { image, avoid, choose, code, cartridge }) : null;
      if (far) return far;
      const at = slot.to.size <= STRETCH ? freeIn(image, STRETCH, avoid) : null;
      if (at === null) return null;
      let used = 0;
      const take = bytes => {
        const room = (bytes + 3) & ~3;
        if (used + room > STRETCH) return null;
        used += room;
        return at + used - room;
      };
      const room = take(slot.to.size);
      // the cartridge's struct, when the copy has all of it
      const held = slot.held !== undefined && cartridge?.(slot.held, slot.to.size).length === slot.to.size ? (offset, bytes) => read(cartridge(slot.held + offset, bytes), 0, bytes) : null;
      return [[slot.address, 4, room], ...makeUp(slot.to, room, 1, image, take, choose, code, [], held, slot.held !== undefined)];
    },
  };
}

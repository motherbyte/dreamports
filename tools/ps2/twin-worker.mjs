// Runs the twins of the PlayStation 2's function check (twin.mjs) in a thread of its own, as a twin that never comes
// back can't be stopped from inside: the check stops the whole thread and starts another. It holds the module the twins
// were built to, with every address folded by its top byte (../lib/wasm-fold.mjs), so each of the console's memories is
// where original.mjs lays it in the image, and compares what a twin leaves there with what the original's function left,
// so the whole memory never crosses between threads. It's told what to do in messages:
//
//   { set: image }      the memory every call starts from, as original.mjs lays it out. Answers { done: true }.
//   { types: name, count }
//                       asks the module's function of that name for the compiler's word on `count` types of a twin,
//                       its arguments' and then what it gives back (twin.mjs, wrapOf). Answers { types }.
//   { call: name, args, changes, chunks, skip, unit }
//                       puts the image back with `changes`, each [address, bytes, value], calls the function with
//                       `args`, each as 64 bits, and compares what it left with the image the original left, the image with `changes`
//                       and the original's `chunks` laid over it, but in the `skip` stretches of the image, each
//                       [from, to]. Answers { gave, differs }, what it gave back and the first place that differs,
//                       { at, ours, theirs } or null, or { stopped: why } when it stopped: on its own, because it
//                       called something nothing built is the twin of ('unbuilt', with which as `unbuilt`), or because
//                       it called through a pointer a function of another kind ('mismatch'). With `unit`,
//                       { number, words }, the vector unit's registers are those words as the call starts, as the
//                       kit's vu_registers takes them, and it answers what the call left them as too, `unit`.
//                       With `unit.memory` too, the unit's data memory is those bytes as the call starts, in the
//                       kit's own memory for it, and it answers what the call left there, `memory`, and each
//                       packet the call sent with XGKICK, `kicks`, { at, memory }: where it starts and the
//                       unit's data memory as it was sent.
//                       With `requests`, what the original asked the console's system for as original.mjs gives it,
//                       and `meanwhile`, what changed as it asked, the twin's requests are held to them, each as
//                       it's made, with the memory then, and answered the same. Where they part it stops there and
//                       answers { asked }, what it asked for and what the original did, or, where only the
//                       memory was other, { differs, asked: { at } }, the request it was made for. A call through a
//                       pointer to a function with no twin, `twins` the addresses of those that have one, is a request
//                       too (#3032), with `needs` as `answers` below has it. Where it's given more than the
//                       registers hold, or a place on the stack that can't be told apart, it answers
//                       { stopped: 'stack' }. One given a place on the original's own stack is given one of the
//                       twin's own locals (#3052), with `frame` and `fresh` as `answers` below has them, and then
//                       `places` comes back too, each { which, address, bytes, lasts }: the request, where the place
//                       is in the original's image, how long the twin's local is from there, and whether it lasts as
//                       long as the call. Until the check has said how the twins' functions keep their stacks it
//                       answers { stopped: 'layouts' }, to be asked again after { layouts }.
//   { layouts: list }   how the module's functions keep their stacks, each [number, slots] as ../gba/twin.mjs's link has
//                       it. Answers { done: true }.
//
// Besides the image there's a stretch where the table sends every address the console has nothing at, `nowhere`, which
// a twin must leave as it was given, empty, as the original would have stopped had it gone there. The module marks each
// 4 KB it writes in a map (../lib/wasm-fold.mjs), so a call's memory is compared, and put back, only where the twin or
// the original wrote, rather than all 34 MB after every call.

import { parentPort, workerData } from 'node:worker_threads';
import { F32, F64, I64, madeUpFunction, typesOf } from '../lib/wasm-called.mjs';
import { CALLED_FROM, CALLED_SP, letsOthersRun, REQUEST, takenBy } from './requests.mjs';
import { leastAt, LINE } from './stack-places.mjs';

const { table, tableAt, written, nowhere, image: size, called = null, twins = [] } = workerData;
// the map of pages a call wrote, a byte each, and the byte after it, set when a copy or a fill reached too many to mark
const PAGE = 4096, PAGES = 0x10000;
class Unbuilt extends Error {}
// the twin asked the console's system for something the original didn't, or with other memory
class Parted extends Error {
  constructor(answer) {
    super('parted');
    this.answer = answer;
  }
}
// the call can't be compared, and why, as `stopped` says it
class Aside extends Error {}
// what answers the twin's requests of the console's system in the call being made, and its calls through a pointer, or
// null: { answer, called, next }, `next` the address the original's next request calls, or null for one of another kind
let answering = null;

const module = new WebAssembly.Module(workerData.module);
const imports = {};
for (const { module: from, name, kind: what } of WebAssembly.Module.imports(module)) {
  if (what !== 'function') throw new Error(`The twins' module takes ${name} from outside, which isn't a function.`);
  (imports[from] ??= {})[name] = name === 'twin_request' ? (...asked) => {
    if (!answering) throw new Unbuilt('the console\'s system');
    return answering.answer(...asked);
  } : name === called ? (address, type) => madeUp(address >>> 0, type)
    : name === workerData.noCode
    ? address => { throw new Unbuilt(`0x${(address >>> 0).toString(16).toUpperCase().padStart(8, '0')}`); }
    : () => { throw new Unbuilt(name); };
}
const { exports } = new WebAssembly.Instance(module, imports);
// how each of the module's functions keeps its stack, a Map of its number to { size, slots }, or null for one whose stack
// can't be told, once the check has said ({ layouts }): each slot { from, bytes }, `from` up from where sp is
let layouts = null;
// A call the module makes through a pointer (#3032): one to a function that has a twin here, or to one of the module's
// own by its number, goes on as it is, and any other is held to the original's and answered, by a function of the
// call's type put in the module's table the first time one is needed. GOES_ON says to the module that it's the former.
const GOES_ON = 0xFFFFFFFF, functions = exports.__indirect_function_table, numbers = functions?.length ?? 0, built = new Set(twins), made = new Map();
const types = called === null ? [] : typesOf(workerData.module);
let calling = 0;
function madeUp(address, type) {
  if (!answering || built.has(address) || (address < numbers && functions.get(address) && answering.next() !== address)) return GOES_ON;
  if (!made.has(type)) {
    const place = functions.grow(1);
    functions.set(place, madeUpFunction(types[type], (...args) => answering.called(calling, types[type], args)));
    made.set(type, place);
  }
  calling = address;
  return made.get(type);
}
// the memory's views, taken again whenever a call has made it grow
let memory, view;
const views = () => {
  if (memory?.buffer !== exports.memory.buffer) {
    memory = new Uint8Array(exports.memory.buffer);
    view = new DataView(exports.memory.buffer);
  }
};
views();
if (size > nowhere.at || nowhere.at + nowhere.bytes > tableAt || tableAt + table.length * 4 > written || written + PAGES + 1 > memory.length) throw new Error('The twins\' memory doesn\'t hold the console\'s memories as folded.');
memory.set(new Uint8Array(Uint32Array.from(table).buffer), tableAt);
const stack = exports.__stack_pointer?.value;
// how much of the module's stack is filled before each call with bytes that mean nothing, other ones each time, so a
// local a twin reads before anything is put there shows
const STALE = 0x10000;
let stale = 0;
// the module's own values as they were before any call, put back before each, as each call of the original starts
// afresh
const own = exports.__data_end ? { from: exports.__global_base?.value ?? 0, to: exports.__data_end.value } : null;
const before = own && memory.slice(own.from, own.to);
let image = new Uint8Array(size);
// the memory as the original leaves it, as far as the call has been followed: the image, but for `laidPages`, the pages
// where it's been changed or the original wrote
let expected = new Uint8Array(size);
const laidPages = new Set();
// where the last call left the memory other than the image, which is put back before the next
let touched = [];
const zeros = new Uint8Array(nowhere.bytes);

// where an address folds to, as the module folds it
const fold = address => ((address & table[(address >>> 24) * 2]) >>> 0) + table[(address >>> 24) * 2 + 1];
// what the image and `nowhere` hold from `from` to `to`, where they're one or the other
const given = (from, to) => (from >= nowhere.at ? zeros.subarray(from - nowhere.at, to - nowhere.at) : image.subarray(from, to));

// the first place the twin's bytes differ from the original's, both at `at` in the image
function firstDifference(ours, theirs, at) {
  if (Buffer.compare(ours, theirs) === 0) return null;
  const i = ours.findIndex((byte, n) => byte !== theirs[n]);
  return { at: at + i, ours: ours[i], theirs: theirs[i] };
}

// lays bytes over the memory as the original has it
function lay(at, bytes) {
  expected.set(bytes, at);
  for (let page = Math.floor(at / PAGE); page * PAGE < at + bytes.length; page++) laidPages.add(page);
}

// a value of 1, 2 or 4 bytes put at an address for the twin and the original alike, unless the console has nothing
// there, and in the twin at `own` when it keeps it elsewhere
function put(address, bytes, value, own = null) {
  const at = fold(address >>> 0);
  if (at + bytes > size) return;
  const made = Uint8Array.from({ length: bytes }, (_, i) => (value >>> (8 * i)) & 0xFF);
  memory.set(made, own ?? at);
  lay(at, made);
}

// The twins' locals as a call through a pointer is made, from the innermost function's up: each { from, bytes } where
// it is in the memory. The module's functions that are running, by their numbers, say whose stacks are there, one above
// another from where sp is. null when that can't be told.
function localsNow() {
  if (!layouts) throw new Aside('layouts');
  const limit = Error.stackTraceLimit;
  Error.stackTraceLimit = Infinity;
  const running = new Error().stack.split('\n').flatMap(line => (/^\s*at .*\bwasm:.*:wasm-function\[(\d+)\]/.exec(line)?.slice(1) ?? []).map(Number));
  Error.stackTraceLimit = limit;
  const locals = [];
  let at = exports.__stack_pointer.value;
  // the first is the function made up for the call
  for (const number of running.slice(1)) {
    const layout = layouts.get(number);
    if (!layout) return null;
    for (const slot of layout.slots) locals.push({ from: at + slot.from, bytes: slot.bytes });
    at += layout.size;
  }
  return at === stack ? locals : null;
}

// the first place the memory differs from the original's, among the pages the twin or the original wrote, but in the
// `skip` stretches
function difference(skip) {
  for (const [start, end] of writtenPages(laidPages)) {
    let from = start;
    for (const [out, back] of [...skip, [end, end]]) {
      if (back < from) continue;
      const to = Math.min(end, out);
      if (to > from) {
        const differs = firstDifference(memory.subarray(from, to), start >= nowhere.at ? given(from, to) : expected.subarray(from, to), from);
        if (differs) return differs;
      }
      from = Math.max(from, back);
      if (from >= end) break;
    }
  }
  return null;
}

// Holds each of the twin's requests of the console's system to the original's, in turn, and answers it as that was.
// `own` is what the original's processor writes without saying, which is only compared as the call ends, `needs` how
// many arguments each call through a pointer is surely given, a Map by where the call is. `frame` is the original's own
// stretch of the stack in the image, { from, to, end }, below where the call starts it and with the arguments above, and
// { code, stack }, where the function's own code is and how it keeps its stack (stack-places.mjs) or null; and `fresh`
// the words of it the original read with nothing written there, each [where in the image, a bit for each byte].
function answers(requests, meanwhile, skip, own, needs, frame, fresh) {
  let made = 0;
  // the original's places on the stack that calls were given, each { which, address, bytes, at, lasts }: `at` where the
  // twin's local is, and `lasts` whether it's the function's own, and not one's that came back since
  const places = [], unwritten = new Set(fresh.flatMap(([at, bits]) => [0, 1, 2, 3].flatMap(n => (bits & (1 << n) ? [at + n] : []))));
  // and what a called function left there, once the twin was given the same
  const left = new Set();
  // where the function keeps its stack, in the image, once it's moved sp
  const base = frame?.stack ? frame.to - frame.stack.size : null;
  const placeOf = (at, which) => places.findLast(place => (place.lasts || place.which === which) && at >= place.address && at < place.address + place.bytes);
  const apart = [...skip, ...own].sort(([a], [b]) => a - b);
  // the original's structures are on its own stack, as it left it, and the twin's wherever it keeps them
  const at = (view, address) => { const place = fold(address >>> 0); return place + 4 <= view.length ? new DataView(view.buffer, view.byteOffset).getUint32(place, true) : 0; };
  const answer = (kind, number, count, ...values) => {
    views();
    const which = made++, theirs = requests[which], ours = { kind, number, args: values.slice(0, count).map(value => Number(BigInt.asUintN(32, value))) };
    if (!theirs) throw new Parted({ asked: { which, ours, theirs: null } });
    const { takes, points, wide } = takenBy(theirs), given = Array.from({ length: 6 }, (_, n) => theirs.given[n * 2]);
    for (const chunk of theirs.chunks) lay(chunk.at, chunk.bytes);
    // what it takes, and anything else the twin says it's given
    const parts = kind !== theirs.kind || number !== theirs.number || count < takes || values.some((value, n) => n < Math.max(takes, count) && !(n === 0 && points) && BigInt.asUintN(32, value) !== BigInt(given[n]))
      || (wide && BigInt.asUintN(64, values[0]) !== (BigInt(theirs.given[1]) << 32n | BigInt(given[0])));
    if (parts) throw new Parted({ asked: { which, ours, theirs: { kind: theirs.kind, number: theirs.number, args: given } } });
    if (points) {
      const other = points(given).find(offset => at(memory, ours.args[0] + offset) !== at(expected, given[0] + offset));
      if (other !== undefined) throw new Parted({ asked: { which, ours, theirs: { kind, number, args: given }, word: { offset: other, ours: at(memory, ours.args[0] + other), theirs: at(expected, given[0] + other) } } });
    }
    over(which, ours, { kind, number, args: given });
    return theirs.answer | 0;
  };
  // the memory as a request is made, held to the original's, and what changes before it's over
  const over = (which, ours, theirs) => {
    const differs = difference(apart);
    if (differs) throw new Parted({ differs, asked: { which, ours, theirs } });
    for (const [n, address, bytes, value] of meanwhile) {
      if (n !== which || !letsOthersRun(theirs.kind)) continue;
      const at = fold(address >>> 0), onStack = frame && at >= frame.from && at < frame.to, place = onStack ? placeOf(at, which) : null;
      if (onStack && !place) throw new Aside('stack');
      put(address, bytes, value, place ? place.at + at - place.address : null);
    }
  };
  // The places on the original's own stack a call through a pointer is given, each [theirs, ours], held to the twin's
  // own locals (#3052). Each of the twin's has to be a local of its own, and over the whole of it, as the C declares it,
  // hold what the original wrote in its place. What the original only reads there, with nothing written, is what the
  // function called leaves there, and the twin is given the same. A place there that points at another is held the same
  // way. `parted(place)` says where they part.
  const held = (which, theirs, pairs, parted) => {
    const locals = localsNow(), sp = fold(theirs.given[CALLED_SP * 2]), inFunction = base !== null && theirs.given[CALLED_FROM * 2] >= frame.code.from && theirs.given[CALLED_FROM * 2] < frame.code.to && sp === base;
    if (!locals) throw new Aside('stack');
    const written = new Set(theirs.written.flatMap(([from, to]) => Array.from({ length: to - from }, (_, n) => from + n)));
    const word = (view, at) => (view[at] | view[at + 1] << 8 | view[at + 2] << 16 | view[at + 3] << 24) >>> 0;
    const seen = new Set(), work = [...pairs];
    for (let pair = work.shift(); pair; pair = work.shift()) {
      const [address, at, argument] = pair, key = `${address} ${at}`;
      if (seen.has(key)) continue;
      seen.add(key);
      const local = locals.find(({ from, bytes }) => at >= from && at < from + bytes);
      if (!local) parted({ argument, none: true });
      const bytes = local.from + local.bytes - at, lasts = base !== null && address >= base;
      const least = inFunction && address >= base ? leastAt(frame.stack, address - base, { written: n => written.has(base + n), unwritten: n => unwritten.has(base + n) }) : 0;
      if (least > bytes) parted({ argument, least, bytes });
      for (let n = 0; n < bytes && address + n < frame.to; n++) {
        const from = address + n, to = at + n;
        if (written.has(from) || left.has(from)) {
          if (expected[from] === memory[to]) continue;
          // a word that's a place on the stack itself, in both
          const start = n - (from % 4), there = start >= 0 ? word(expected, address + start) : 0, here = start >= 0 ? word(memory, at + start) : 0;
          if (start >= 0 && start + 4 <= bytes && fold(there) >= sp && fold(there) < frame.to && here >= exports.__stack_pointer.value && here < stack) {
            work.push([fold(there), here, argument]);
            n = start + 3;
            continue;
          }
          parted({ argument, offset: n, ours: memory[to], theirs: expected[from] });
        } else if (unwritten.has(from)) {
          memory[to] = expected[from];
          if (lasts) left.add(from);
        }
      }
      places.push({ which, address, bytes, at, lasts });
    }
  };
  // A call through a pointer: to the same address, given the same in the registers its type says it's given them in,
  // eight whole numbers and eight floats at most, and no fewer than the original's code surely gives. An argument the
  // original's code doesn't surely give, and the twin's type hasn't, isn't compared.
  const called = (address, { params }, args) => {
    views();
    const which = made++, theirs = requests[which], numbers = args.map(value => Number(BigInt.asUintN(32, BigInt(value))));
    const ours = { kind: REQUEST.call, number: address, args: numbers };
    if (!theirs) throw new Parted({ asked: { which, ours, theirs: null } });
    for (const chunk of theirs.chunks) lay(chunk.at, chunk.bytes);
    let integers = 0, floats = 0;
    const places = params.map(kind => (kind === F32 ? 8 + floats++ : integers++)), given = places.map(place => theirs.given[place * 2]);
    const original = { kind: theirs.kind, number: theirs.number, args: theirs.kind === REQUEST.call ? given : Array.from({ length: 6 }, (_, n) => theirs.given[n * 2]) };
    if (theirs.kind !== REQUEST.call || theirs.number >>> 0 !== address) throw new Parted({ asked: { which, ours, theirs: original } });
    if (integers > 8 || floats > 8) throw new Aside('stack');
    // a place on the original's own stack, which the twin keeps elsewhere
    const sp = fold(theirs.given[CALLED_SP * 2]), onStack = params.map((kind, n) => frame && kind !== F32 && kind !== F64 && fold(given[n]) >= sp && fold(given[n]) < frame.to);
    const others = params.map((kind, n) => !onStack[n] && (kind === I64 || kind === F64 ? BigInt.asUintN(64, BigInt(args[n])) !== (BigInt(theirs.given[places[n] * 2 + 1]) << 32n | BigInt(given[n])) : numbers[n] !== given[n]));
    if (others.includes(true)) {
      // an address above where the call starts the stack, or left below it, which nothing says what is
      if (frame && others.some((other, n) => other && params[n] !== F32 && fold(given[n]) >= frame.from && fold(given[n]) < frame.end)) throw new Aside('stack');
      throw new Parted({ asked: { which, ours, theirs: original } });
    }
    const need = needs.get(theirs.given[CALLED_FROM * 2]);
    if (need && (need.integers > integers || need.floats > floats)) throw new Parted({ asked: { which, ours, theirs: original, short: { ...need, given: { integers, floats } } } });
    if (onStack.includes(true)) held(which, theirs, onStack.flatMap((is, n) => (is ? [[fold(given[n]), numbers[n], n]] : [])), place => { throw new Parted({ asked: { which, ours, theirs: original, place } }); });
    over(which, ours, original);
    // one that gives back a place it was given gives the twin its own
    const back = onStack.includes(true) ? places.find(place => place.which === which && fold(theirs.answer >>> 0) >= place.address && fold(theirs.answer >>> 0) < place.address + place.bytes) : null;
    return BigInt(back ? back.at + fold(theirs.answer >>> 0) - back.address : theirs.answer | 0);
  };
  return { answer, called, places, next: () => (requests[made]?.kind === REQUEST.call ? requests[made].number >>> 0 : null), made: () => made };
}

// The stretches of the image and of `nowhere` a call may have left other than they were: the pages the map says it
// wrote, and those of `more`, joined where they touch, or all of both when it wrote too many to say.
function writtenPages(more = new Set()) {
  const map = memory.subarray(written, written + PAGES + 1);
  if (map[PAGES]) return [[0, size], [nowhere.at, nowhere.at + nowhere.bytes]];
  // found by the marks, each a 1, as a call that asks the console's system for much is compared at each request
  const marked = new Set(more), pages = [];
  for (let page = map.indexOf(1); page >= 0; page = map.indexOf(1, page + 1)) marked.add(page);
  for (const page of [...marked].sort((a, b) => a - b)) {
    for (const [from, to] of [[0, size], [nowhere.at, nowhere.at + nowhere.bytes]]) {
      const start = Math.max(from, page * PAGE), end = Math.min(to, (page + 1) * PAGE);
      if (start >= end) continue;
      if (pages.length && pages.at(-1)[1] === start) pages.at(-1)[1] = end;
      else pages.push([start, end]);
    }
  }
  return pages;
}

parentPort.on('message', message => {
  if (message.set) {
    image = message.set;
    views();
    memory.set(image, 0);
    expected.set(image, 0);
    laidPages.clear();
    memory.fill(0, nowhere.at, nowhere.at + nowhere.bytes);
    memory.fill(0, written, written + PAGES + 1);
    touched = [];
    parentPort.postMessage({ done: true });
    return;
  }
  if (message.layouts) {
    layouts = new Map(message.layouts.map(([number, slots]) => {
      if (!slots) return [number, null];
      // a function moves sp by a whole number of quadwords, and each of its locals is so far down from where it was
      const depth = Math.max(0, ...slots.map(([down]) => down)), size = Math.ceil(depth / LINE) * LINE;
      return [number, { size, slots: slots.map(([down, bytes]) => ({ from: size - down, bytes })) }];
    }));
    parentPort.postMessage({ done: true });
    return;
  }
  if (message.types) {
    parentPort.postMessage({ types: Array.from({ length: message.count }, (_, k) => exports[message.types](k) >>> 0) });
    return;
  }
  views();
  // the image back as it was where the last call left it otherwise, the module's own values and its stack
  for (const [from, to] of touched) memory.set(given(from, to), from);
  for (const page of laidPages) {
    const to = Math.min(size, (page + 1) * PAGE), was = image.subarray(page * PAGE, to);
    memory.set(was, page * PAGE);
    expected.set(was, page * PAGE);
  }
  touched = [];
  laidPages.clear();
  memory.fill(0, written, written + PAGES + 1);
  if (own) memory.set(before, own.from);
  if (stack !== undefined) exports.__stack_pointer.value = stack;
  if (stack !== undefined && message.requests) memory.fill(1 + (stale = (stale * 5 + 77) % 255), stack - STALE, stack);
  for (const [where, bytes, value] of message.changes) put(where, bytes, value);
  const skip = [...message.skip].sort(([a], [b]) => a - b), requests = message.requests ?? [];
  const asked = answers(requests, message.meanwhile ?? [], skip, message.own ?? [], message.needs ?? new Map(), message.frame ?? null, message.fresh ?? []);
  // a vector unit's registers, as the kit keeps them for a twin
  const registersAt = set => exports.vu_registers(message.unit.number, set) >>> 0;
  if (message.unit && exports.vu_registers) {
    const at = registersAt(0);
    views();
    message.unit.words.forEach((word, n) => view.setUint32(at + n * 4, word, true));
    registersAt(1);
    if (message.unit.memory) {
      const at = exports.vu_data(message.unit.number) >>> 0;
      views();
      memory.set(message.unit.memory, at);
    }
  }
  let gave;
  answering = message.requests ? asked : null;
  try {
    gave = BigInt.asUintN(64, exports[message.call](...message.args.map(value => BigInt.asUintN(64, BigInt(value)))));
  } catch (error) {
    views();
    touched.push([0, size], [nowhere.at, nowhere.at + nowhere.bytes]);
    if (error instanceof Parted) parentPort.postMessage(error.answer);
    else if (error instanceof Aside) parentPort.postMessage({ stopped: error.message });
    else if (error instanceof Unbuilt) parentPort.postMessage({ stopped: 'unbuilt', unbuilt: error.message });
    else if (error instanceof WebAssembly.RuntimeError && /signature mismatch/.test(error.message)) parentPort.postMessage({ stopped: 'mismatch' });
    else parentPort.postMessage({ stopped: String(error.message ?? error) });
    return;
  }
  views();
  touched.push(...writtenPages());
  // a twin that came back without asking for all the original did
  if (asked.made() < requests.length) {
    const theirs = requests[asked.made()];
    parentPort.postMessage({ asked: { which: asked.made(), ours: null, theirs: { kind: theirs.kind, number: theirs.number, args: theirs.kind === REQUEST.call ? [] : Array.from({ length: 6 }, (_, n) => theirs.given[n * 2]) } } });
    return;
  }
  // what may differ: what the twin wrote and what the original wrote
  for (const chunk of message.chunks) lay(chunk.at, chunk.bytes);
  const differs = difference(skip);
  let unit = null;
  if (message.unit && exports.vu_registers) {
    const at = registersAt(0);
    views();
    unit = Array.from(message.unit.words, (_, n) => view.getUint32(at + n * 4, true));
  }
  let left = null, kicks = null;
  if (message.unit?.memory && exports.vu_data) {
    const at = exports.vu_data(message.unit.number) >>> 0, size = message.unit.memory.length;
    views();
    left = memory.slice(at, at + size);
    // the packets the build's own vu_kicked kept: how many, then where each starts, and the memory as each was sent
    const list = exports.__twin_kicks() >>> 0, held = exports.__twin_kicked() >>> 0, count = view.getUint32(list, true);
    kicks = Array.from({ length: count }, (_, n) => ({ at: view.getUint32(list + 4 + n * 4, true), memory: memory.slice(held + n * size, held + (n + 1) * size) }));
  }
  parentPort.postMessage({ gave, differs, unit, memory: left, kicks, places: asked.places.map(({ which, address, bytes, lasts }) => ({ which, address, bytes, lasts })) });
});
parentPort.postMessage({ ready: true });

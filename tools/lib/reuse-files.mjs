// Whole files of C taken from one game to another on the same console, for `npm run dp -- libraries --reuse --write`
// (#3077). Two games with one engine have its functions in the same files, so a file comes over as it is, with its
// headers, the functions this game has too, and every address of the other game's in them changed for this one's: in
// the comment that says which function a twin is the twin of, in the runs of the console's time, and in the names that
// are labels, such as gUnknown_03004C54. It writes text and proves nothing: each twin is then proven on the copy.
//
// Which function is which comes from the code of both copies. A function of one game whose code, every address
// masked, is the other's and no one else's is a pair. Then a pair leads to more: what both call at the same place, the
// values both name at the same place, the function beside each, when its code is the same too, which is how the many
// functions of two bytes are told apart, and what sits between two pairs, when nothing else there has its code.

import { extractFunctionSpan } from './permute-c.mjs';

const HEX8 = n => (n >>> 0).toString(16).toUpperCase().padStart(8, '0');
// a function this short is the same as others by chance, so it starts no pair: another pair has to lead to it
const LONG_ENOUGH = 24;
// how many functions apart two pairs can be for what's between them to be looked at
const NEAR = 60;
const pointer = word => word >>> 24 >= 0x02 && word >>> 24 <= 0x09;

// where a Thumb call at `at` goes, or null when the two halfwords there are no call
function callAt(bytes, at, address) {
  if (at + 3 >= bytes.length) return null;
  const high = bytes.readUInt16LE(at), low = bytes.readUInt16LE(at + 2);
  if ((high & 0xF800) !== 0xF000 || (low & 0xF800) !== 0xF800) return null;
  return address + at + 4 + ((((high & 0x7FF) << 12) | ((low & 0x7FF) << 1)) << 9 >> 9);
}

/**
 * Which function and which value of one game is which of the other's: { functions, calls, values, spans, clashes }.
 * `functions` is a Map of an address in the first to the address in the second of a function with the same code,
 * `calls` one of each function both call from the same place, whether its code is the same or not, `values` one of each
 * address both keep at the same place, `spans` the same pairs with their sizes, { address, size, other }, and
 * `clashes` the addresses whose places said two things as often, in neither.
 * `from` and `to` are each { functions, read }: the code map's functions, { address, size }, and the copy's bytes.
 */
export function pairGames({ from, to, shortHash }) {
  const side = ({ functions, read }) => {
    const list = functions.filter(f => !f.bytes).sort((a, b) => a.address - b.address), at = new Map(), same = new Map();
    list.forEach((f, i) => {
      const bytes = read(f.address, f.size);
      if (!bytes || bytes.length !== f.size) return;
      const code = `${f.size}\n${shortHash(bytes)}`;
      at.set(f.address, { ...f, i, bytes, code });
      if (!same.has(code)) same.set(code, []);
      same.get(code).push(f.address);
    });
    return { list, at, same };
  };
  const a = side(from), b = side(to);
  const functions = new Map(), taken = new Set(), called = new Map(), kept = new Map(), todo = [];
  const pair = (x, y) => {
    if (functions.has(x) || taken.has(y) || !a.at.has(x) || a.at.get(x).code !== b.at.get(y)?.code) return;
    functions.set(x, y);
    taken.add(y);
    todo.push([x, y]);
  };
  // each place that names something of both is a vote, as one pair of functions alike by chance can say what isn't so
  const say = (votes, x, y) => {
    if (!votes.has(x)) votes.set(x, new Map());
    votes.get(x).set(y, (votes.get(x).get(y) ?? 0) + 1);
  };
  for (const [code, here] of a.same) {
    const there = b.same.get(code);
    if (here.length === 1 && there?.length === 1 && a.at.get(here[0]).size >= LONG_ENOUGH) pair(here[0], there[0]);
  }
  // between two pairs, a function whose code one other has there, and no other of its own game's there, is its pair
  const between = () => {
    const known = a.list.filter(f => functions.has(f.address));
    for (let i = 1; i < known.length; i++) {
      const [low, high] = [known[i - 1], known[i]].map(f => b.at.get(functions.get(f.address)).i), first = a.at.get(known[i - 1].address).i, last = a.at.get(known[i].address).i;
      if (last - first < 2 || high - low < 2 || last - first > NEAR || high - low > NEAR) continue;
      const ofCode = list => {
        const codes = new Map();
        for (const code of list) codes.set(code.code, [...codes.get(code.code) ?? [], code.address]);
        return codes;
      };
      const ours = ofCode(a.list.slice(first + 1, last).map(f => a.at.get(f.address)).filter(Boolean)), theirs = ofCode(b.list.slice(low + 1, high).map(f => b.at.get(f.address)).filter(Boolean));
      for (const [code, here] of ours) if (here.length === 1 && theirs.get(code)?.length === 1) pair(here[0], theirs.get(code)[0]);
    }
    return todo.length > 0;
  };
  while (todo.length || between()) {
    const [x, y] = todo.pop(), ours = a.at.get(x), theirs = b.at.get(y);
    for (let at = 0; at + 1 < ours.size; at += 2) {
      const goes = callAt(ours.bytes, at, x), goesThere = callAt(theirs.bytes, at, y);
      if (goes !== null && goesThere !== null) {
        if (a.at.has(goes) && b.at.has(goesThere)) {
          say(called, goes, goesThere);
          pair(goes, goesThere);
        }
        at += 2;
      } else if ((x + at) % 4 === 0 && (y + at) % 4 === 0 && at + 3 < ours.size) {
        const word = ours.bytes.readUInt32LE(at), wordThere = theirs.bytes.readUInt32LE(at);
        if (!pointer(word) || !pointer(wordThere)) continue;
        if (word & 1 && wordThere & 1 && a.at.has(word - 1) && b.at.has(wordThere - 1)) {
          say(called, word - 1, wordThere - 1);
          pair(word - 1, wordThere - 1);
        } else say(kept, word, wordThere);
      }
    }
    for (const step of [-1, 1]) {
      const beside = a.list[ours.i + step], besideThere = b.list[theirs.i + step];
      if (beside && besideThere) pair(beside.address, besideThere.address);
    }
  }
  const clashes = new Set();
  const counted = votes => new Map([...votes].flatMap(([x, all]) => {
    const [[y, most], [, next] = [null, 0]] = [...all].sort((one, other) => other[1] - one[1]);
    if (most > next) return [[x, y]];
    clashes.add(x);
    return [];
  }));
  // what a call said of a function whose pair says otherwise is the pair's
  const calls = new Map([...counted(called), ...functions]);
  const spans = [...functions].map(([address, other]) => ({ address, size: a.at.get(address).size, other }));
  return { functions, calls, values: counted(kept), spans, clashes };
}

// where a function's own first line starts, past the directives and comments its span takes in before it
function firstLine(source, { start, bodyStart }) {
  let at = start;
  for (const [all] of source.slice(start, bodyStart).matchAll(/\/\*[\s\S]*?\*\/\s*|^[ \t]*(?:#(?:.*\\\n)*.*|\/\/.*)\n\s*/gm)) at = source.indexOf(all, at) + all.length;
  return at;
}

const commentBefore = (source, start) => {
  const before = source.slice(0, start).trimEnd();
  if (!before.endsWith('*/')) return start;
  const open = before.lastIndexOf('/*');
  return open < 0 ? start : open;
};

const LABEL = /\b((?:[A-Za-z]+_)*(?:gUnknown|sub|D|unk|func)_)(0?[2-9][0-9A-Fa-f]{6})\b/g;

/** A text with every name that is a label, such as gUnknown_03004C54 or sub_8007858, said as the other game has it:
 *  `where` gives an address's other, or undefined. Those it has none for go to `left`, a Set, when there is one. A name
 *  that `given` has at another address than it says is no label there, as one taken from another game's, and stays. */
export function moveLabels(text, where, left = null, given = new Map()) {
  return text.replace(LABEL, (name, start, digits) => {
    if (given.has(name) && given.get(name) !== parseInt(digits, 16)) return name;
    const other = where(parseInt(digits, 16));
    if (other === undefined) {
      left?.add(name);
      return name;
    }
    return start + HEX8(other).slice(8 - digits.length);
  });
}

/** Whether the other game has a twin's function, { address, size, pieces }, every piece of it, as far from its start. */
export const isShared = (twin, pairs) => (twin.pieces ?? [twin.address]).every(piece => pairs.functions.has(piece) && pairs.functions.get(piece) - pairs.functions.get(twin.address) === piece - twin.address);

/**
 * One file of C as the other game has it: { text, kept, left, unknown }. `twins` are the file's functions that are twins,
 * { name, address, size } and its `pieces` when the code map has it in some, `pairs` what pairGames found,
 * `given` the address of each name in the file's own game. A twin whose function the other game has too is kept, with
 * its addresses moved, and any other goes, with the comment before it, to `left`, { name, address, text }, the text as
 * a start for writing this game's own, and with it those of `helpers`, the names of the file's functions that are no
 * twins, that nothing kept calls. `unknown` are the addresses and labels in what is kept that nothing says the
 * place of in the other game.
 */
export function moveFile({ source, twins, helpers = [], pairs, given = new Map() }) {
  // a helper, which is no function of the original, goes with the last twin that stays behind and calls it
  const spanOf = new Map([...twins.map(twin => twin.name), ...helpers].map(name => [name, extractFunctionSpan(source, name)]));
  const gone = new Set(twins.filter(twin => !isShared(twin, pairs)).map(twin => twin.name));
  for (let more = true; more;) {
    more = false;
    for (const name of helpers) {
      if (gone.has(name) || !spanOf.get(name)) continue;
      let rest = source;
      for (const each of [...gone, name]) if (spanOf.get(each)) rest = rest.replace(spanOf.get(each).text, () => '');
      if (new RegExp(`\\b${name}\\b`).test(rest.replace(/\/\*[\s\S]*?\*\/|\/\/.*/g, ' '))) continue;
      gone.add(name);
      more = true;
    }
  }
  const spans = [...twins, ...helpers.filter(name => gone.has(name)).map(name => ({ name, address: null }))].map(twin => ({ ...twin, span: spanOf.get(twin.name) })).filter(twin => twin.span)
    .map(twin => ({ ...twin, start: commentBefore(source, firstLine(source, twin.span)), end: twin.span.end })).sort((x, y) => x.start - y.start);
  const within = address => pairs.spans.find(span => address >= span.address && address < span.address + span.size);
  const where = address => {
    const even = address & ~1, odd = address & 1;
    const start = pairs.functions.get(even) ?? pairs.calls.get(even);
    if (start !== undefined) return start + odd;
    const span = within(even);
    if (span) return span.other + address - span.address;
    return pairs.values.get(address);
  };
  const unknown = new Set(), kept = [], left = [];
  const move = (text, missing) => moveLabels(text, where, missing, given).replace(/\b0x(08[0-9A-Fa-f]{6})(u?)\b/g, (all, digits, u) => {
    const other = where(parseInt(digits, 16));
    if (other === undefined) {
      if (digits !== '08000000') missing?.add(all);
      return all;
    }
    return `0x${HEX8(other)}${u}`;
  });
  let text = '', at = 0;
  for (const twin of spans) {
    text += move(source.slice(at, twin.start), unknown);
    const own = source.slice(twin.start, twin.end);
    at = twin.end;
    if (!gone.has(twin.name)) {
      text += move(own, unknown);
      kept.push({ name: twin.name, address: pairs.functions.get(twin.address) });
    } else {
      left.push({ name: twin.name, address: twin.address, text: move(own, null) });
      // and the lines between it and what comes next
      at += /^\s*/.exec(source.slice(at))[0].length;
      text = text && `${text.trimEnd()}\n\n`;
    }
  }
  text += move(source.slice(at), unknown);
  return { text: `${text.trimEnd()}\n`, kept, left, unknown: [...unknown] };
}

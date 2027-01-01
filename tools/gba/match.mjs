// What match does for a Game Boy Advance game (../match.mjs): builds one file of C with the console's compiler
// (agbcc.mjs), turns what comes out into bytes (thumb.mjs), fills in every address a linker would, with each name's
// address in the original, and compares each function with the original's bytes. Nothing here knows where a game's
// files are or how the original is read: match gives it the file, the names' addresses and what reads the original, and
// a test gives it its own (test/match.mjs).

import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, renameSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, relative, sep } from 'node:path';
import { loadClang } from '../lib/clang.mjs';
import { inOwnFolder } from '../lib/own-build.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { inOrder } from '../lib/stretches.mjs';
import { namesOf } from '../portmap.mjs';
import { snesTwinsIn } from '../snes/contracts.mjs';
import { assemble } from './thumb.mjs';
import { compilerPath, COMPILERS } from './agbcc.mjs';

// the word a file can ask about, to tell this build from a Dreamport's: #ifdef MATCHING
const DEFINE = 'MATCHING';
// a flag that says how the code is made, which is all a game's proof/original.json may give the compiler: none that
// names a file
const FLAG = /^-[mfOW][\w=-]*$/;
const CARTRIDGE = 0x08000000;

// a compiler's name and flags, checked
function compilerOf(given, where, what) {
  if (!Object.hasOwn(COMPILERS, given.name)) throw new Error(`${where} names the compiler "${given.name}"${what}, and the tools have ${Object.keys(COMPILERS).join(' and ')}.`);
  if (!Array.isArray(given.flags) || !given.flags.every(flag => typeof flag === 'string' && FLAG.test(flag))) {
    throw new Error(`${where} needs the compiler's "flags"${what} as a list of those that say how the code is made, such as "-O2" and "-mthumb-interwork".`);
  }
  return { name: given.name, flags: given.flags };
}

/**
 * A game's compiler as its proof/original.json gives it, { name, flags, stretches }, checked, or an error that says
 * what it needs. `stretches` are the parts of the cartridge built another way, as a library the game was given
 * already built was, each { from, to, name, flags }, with its first and last address: `"stretches": [{ "from":
 * "08096AA0", "to": "0809B376", "name": "old_agbcc", "flags": [...] }]` in the compiler's own object.
 */
export function readCompiler(original, where) {
  const { compiler } = original;
  if (!compiler) throw new Error(`${where} doesn't say which compiler built the original: it needs "compiler": { "name": "agbcc" or "old_agbcc", "flags": [...] } (tools/README.md, Matching the original's bytes).`);
  const stretches = (compiler.stretches ?? []).map(stretch => {
    const address = /^[0-9A-F]{8}$/;
    if (!address.test(stretch?.from) || !address.test(stretch?.to) || parseInt(stretch.from, 16) > parseInt(stretch.to, 16)) {
      throw new Error(`${where} needs each of the compiler's "stretches" as { "from", "to", "name", "flags" }, its first and last address as eight capital hexadecimal digits.`);
    }
    return { from: parseInt(stretch.from, 16), to: parseInt(stretch.to, 16), ...compilerOf(stretch, where, ` for ${stretch.from} to ${stretch.to}`) };
  });
  if (!Array.isArray(compiler.stretches ?? [])) throw new Error(`${where} needs the compiler's "stretches" as a list.`);
  return { ...compilerOf(compiler, where, ''), stretches: inOrder(stretches, where) };
}

/** The compiler that built the original's code at `address`, { name, flags }: a stretch's, or the game's own. */
export function compilerAt(compiler, address) {
  const stretch = compiler.stretches?.find(each => address >= each.from && address <= each.to);
  return stretch ? { name: stretch.name, flags: stretch.flags } : { name: compiler.name, flags: compiler.flags };
}

/** The address the first name in `text` means, as portmap reads names, or null: a number is an address in the copy, and
 *  a label one in the release the game's labels come from, moved by the game's `shifts` (portmap.mjs). Names are as
 *  the code of a game on `console` writes them, the Game Boy Advance's unless it says. */
export function addressIn(text, shifts = [], console = 'gba') {
  const { pattern, bases, address: of } = namesOf(console);
  for (const [, label, digits] of text.matchAll(pattern)) {
    const address = of(digits);
    if (bases.has(address)) continue;
    return label ? address - (shifts.find(s => address >= s.from && address <= s.to)?.by ?? 0) : address;
  }
  return null;
}

// a PlayStation 2 code map's key for a function outside the program the disc boots, or a vector unit's, as a comment
// writes it: 0x00000120@MODULE.IRX, 0x00340010~vu, 0x00000048@DATA/MODELS.BIN~vu
const KEYED = /\b0x([0-9A-Fa-f]{8})(?:@([^\s*~]+?))?(~vu)?(?=:?(?:[\s*]|$))/g;

/** The function of a PlayStation 2 game a comment names by its code map's key, when it's in another program of the
 *  disc than the one it boots, or is a vector unit's program: { address, program, vu }, as the code map has them
 *  (../lib/proof-files.mjs), or null for a comment that names none. */
export function keyIn(text) {
  for (const [, digits, program, vu] of text.matchAll(KEYED)) if (program || vu) return { address: parseInt(digits, 16), ...(program ? { program } : {}), ...(vu ? { vu: true } : {}) };
  return null;
}

/** The last function of a run a twin's comment names, as in `0x08001AA4 to 0x0800258E`, or null: a twin of one
 *  routine the code map holds as several functions, each running on into the next, is a twin of each of them, from the
 *  first address to the second, and its bytes are compared with all of theirs together. A run starts at the twin's own
 *  function, `own` when it's given, and any other two addresses are words: two values, or some other function's (#2910). */
export function throughIn(text, shifts = [], console = 'gba', own = null) {
  const found = [...text.matchAll(namesOf(console).pattern)];
  for (let i = 0; i + 1 < found.length; i++) {
    const [first, second] = [found[i], found[i + 1]];
    if (!/^\s+to\s+$/.test(text.slice(first.index + first[0].length, second.index))) continue;
    const from = addressIn(first[0], shifts, console), to = addressIn(second[0], shifts, console);
    if (own !== null && from !== own) continue;
    return from !== null && to !== null && to > from ? to : null;
  }
  return null;
}

/** What a twin's comment says of how its original takes and gives in registers, `dp:registers r3 = <C>`: { gives,
 *  expression, text, takes }, the register it gives back in, the C over r0 to r7 that works out what it gives, the
 *  words as written, and how many registers from r0 the call takes, 4 or up to r7 when the C names one (#1728); or
 *  null for a twin of a function as C calls one. A routine that gives nothing back is written with no `rN =`, as
 *  `dp:registers ChnVolSetAsm((struct MixerSource *)r4, (struct MP2KTrack *)r5)`, and `gives` is then null. The C
 *  ends with its line, or where the comment does. */
export function registersIn(text) {
  const found = /\bdp:registers\s+(?:r(\d{1,2})\s*=\s*)?([^\n]*?)\s*(?:\*\/)?\s*$/m.exec(text);
  if (!found || (found[1] !== undefined && Number(found[1]) > 12) || !found[2]) return null;
  const takes = Math.max(3, ...[...found[2].matchAll(/\br([0-7])\b/g)].map(named => Number(named[1]))) + 1;
  return { gives: found[1] === undefined ? null : Number(found[1]), expression: found[2], text: found[0].replace(/\s*\*\/\s*$/, '').trim(), takes };
}

/** The last function of the run a twin is the twin of, among `functions`, those of the code map an address alone names
 *  (../lib/proof-files.mjs, namedByAddress), or null for a twin of one
 *  function: as its comment names it, `0x08001AA4 to 0x0800258E`, or for a twin that gives its routine's length,
 *  `dp:run 16`, the function that ends where the routine does. */
export function throughOf(twin, functions) {
  if (twin.through !== undefined && twin.through !== null) return twin.through;
  if (!twin.runBytes || twin.address === null || twin.address === undefined) return null;
  const end = twin.address + twin.runBytes;
  return functions.find(f => f.address > twin.address && f.address + f.size === end)?.address ?? null;
}

// A twin of a function at an address code uses as the base of others, as a Game Boy Advance cartridge's first
// instruction at 0x08000000, which a comment names with the twin's own name right after it, as in
// `/** 0x08000000, CartridgeStart: ... */`: elsewhere such an address is a base, and names no function (#1721).
function namedBase(text, name, console) {
  const { bases, address: of } = namesOf(console);
  const found = new RegExp(`\\b0x([0-9A-Fa-f]{8})\\s*,\\s*${name}\\b`).exec(text);
  return found && bases.has(of(found[1])) ? of(found[1]) : null;
}

/** Those of `functions` from `from` through the one at `through`, each { address, size, key }, when each starts
 *  where the one before ends, as one routine's do; or null when they don't, or no function starts at either end.
 *  A packed program's routine can start with the same bytes as one of the cartridge's and go on with its own: the code
 *  map has its start as one of `copies`, the cartridge's code found in memory, and its rest as a function. The run then
 *  starts with that piece, { address, size, key: null }, which is no function of the code map's (#3039). And the end of
 *  a function can be one of its own too, where a recording ran it with other bytes before it: one that ends where the
 *  run has got to is part of it. */
export function runIn(functions, from, through, copies = []) {
  const run = functions.filter(f => f.address >= from && f.address <= through).sort((a, b) => a.address - b.address);
  if (!run.length || run.at(-1).address !== through) return null;
  if (run[0].address !== from) {
    if (!copies.some(copy => !copy.packed && copy.ram <= from && copy.ram + copy.size === run[0].address)) return null;
    run.unshift({ address: from, size: run[0].address - from, key: null });
  }
  let end = run[0].address + run[0].size;
  for (const f of run.slice(1)) {
    if (f.address === end) end += f.size;
    else if (f.address + f.size !== end) return null;
  }
  return run;
}

/** How many bytes a run holds, from its first function's start to its last's end. */
export const runSize = run => run.at(-1).address + run.at(-1).size - run[0].address;

// a name that is a label and nothing else
const LABEL = /^[A-Za-z][A-Za-z0-9]*_0?[238][0-9A-Fa-f]{6}$/;
// a label that says it's code: in the work RAM, where a game keeps its values and unpacks a program at other times, one
// address can be a value's and a function's
const CODE_LABEL = /^(sub|FUN|func)_/i;

/** What finds the address of a name a file uses and doesn't define, as its code keeps it, or null. `named` is a Map of
 *  the names a game gives addresses (its proof/addresses/), which come first; `twins` a Map of each twin's name in
 *  the version's other files to the Set of addresses it's given, used when it's one; and a name that is a label says
 *  its own. A twin is Thumb code, whose address is kept odd, and so is a label where `startsFunction` says a function
 *  of the original's starts, in the work RAM when the label says it's code. Any other label keeps the address it's written with, odd for a table of bytes at an odd
 *  place, such as gUnknown_0868130B, which addressIn, reading every address as a function's start, makes even. */
export function addressFinder({ named = new Map(), twins = new Map(), shifts = [], startsFunction = () => false }) {
  return name => {
    if (named.has(name)) return named.get(name);
    if (twins.get(name)?.size === 1) return [...twins.get(name)][0] | 1;
    const label = LABEL.test(name) ? addressIn(name, shifts) : null;
    if (label === null) return null;
    if ((label >= CARTRIDGE || CODE_LABEL.test(name)) && startsFunction(label)) return label | 1;
    return label | (parseInt(name.at(-1), 16) & 1);
  };
}

// A file of C read three ways: `code`, with every comment and every text in quotes blanked, so nothing in them reads
// as code, `kept`, with only its comments blanked, and the `comments`, each { from, to, text }
function lex(text) {
  let code = '', kept = '';
  const comments = [];
  for (let i = 0; i < text.length;) {
    const two = text.slice(i, i + 2);
    let end = i + 1;
    if (two === '//') end = text.indexOf('\n', i) < 0 ? text.length : text.indexOf('\n', i);
    else if (two === '/*') end = text.indexOf('*/', i + 2) < 0 ? text.length : text.indexOf('*/', i + 2) + 2;
    else if (text[i] === '"' || text[i] === '\'') {
      for (end = i + 1; end < text.length && text[end] !== text[i] && text[end] !== '\n'; end++) if (text[end] === '\\') end++;
      end++;
    } else {
      kept += text[i];
      code += text[i++];
      continue;
    }
    const comment = two === '//' || two === '/*';
    if (comment) comments.push({ from: i, to: end, text: text.slice(i, end) });
    code += text.slice(i, end).replace(/[^\n]/g, ' ');
    kept += comment ? text.slice(i, end).replace(/[^\n]/g, ' ') : text.slice(i, end);
    i = end;
  }
  return { code, kept, comments };
}

/** A file of C as what it's built from: without its comments, and with each run of spaces as one. */
export const codeOf = text => lex(text).kept.replace(/\s+/g, ' ').trim();

/** The functions a file of C defines, each { name, address, line, own, code, unaligned }: `address` is the function of the original it's
 *  the twin of, which the comment just above it names, or else its own name when that's a label, or null, and null
 *  with `keyed`, { address, program, vu }, for a PlayStation 2 function the comment names by its key (keyIn), which is
 *  in no memory the boot program's addresses name, `own`
 *  whether it's the file's own, a static function no other file can name, and `code` what it's written as, from its
 *  first word to its last brace, without its comments and with each run of spaces as one, which is what a proof of
 *  it is a proof of (../lib/proofs.mjs). A file of a shared library names no address: `given`, a Map of its twins'
 *  names to where the version's copy has each (../lib/libraries.mjs), says them instead. On the Super Nintendo a twin
 *  is what a contract line calls, `dp:twin` and the original's function, as the 65816's functions take their values in
 *  registers C can't name (../snes/contracts.mjs). A #define can be a twin too, one of a shared library's function under
 *  another name, `renames`, for a second copy of the library (takenAgain). */
export const twinsIn = (text, shifts = [], given = null, console = 'gba') => (console === 'snes' ? snesTwinsIn(text) : piecesIn(text, shifts, given, console).functions);

// A shared library's function taken a second time (#3020): a program the cartridge keeps packed can have a copy of its
// own of a library the game has, at other addresses. A file of the version gives each of the library's functions there a
// name of its own and then includes the library's C, and the comment right above such a #define heads that twin as it
// would its definition: its new name, and the address of the original's, or the run of them it is the twin of
function takenAgain(text, comments, line, define, shifts, console) {
  const [, renames, name] = /^#[ \t]*define[ \t]+([A-Za-z_]\w*)[ \t]+([A-Za-z_]\w*)\s*$/.exec(define) ?? [];
  const above = name && comments.findLast(comment => comment.to <= line);
  if (!above || !above.text.startsWith(`/** ${name}, 0x`) || !/^[ \t]*\n[ \t]*$/.test(text.slice(above.to, line))) return null;
  const address = addressIn(above.text, shifts, console);
  if (address === null) return null;
  const through = throughIn(above.text, shifts, console, address);
  return { name, address, renames, ...(through === null ? {} : { through }), line: text.slice(0, line).split('\n').length, own: false, code: define.replace(/\s+/g, ' ').trim() };
}

/** A file of C in pieces: the `functions` it defines, as twinsIn gives them, and the `rest`, everything it holds
 *  outside them, in order, each { text, pre }: a line for the preprocessor, with `pre`, or a declaration up to its ;,
 *  without its comments and with each run of spaces as one. It's what every function of the file is built with
 *  beside its own code, so a proof is of it too (../lib/proofs.mjs), and a step that changes it changes more than
 *  the functions it names (../lib/proven-step.mjs). */
export function piecesIn(text, shifts = [], given = null, console = 'gba') {
  const { code, kept, comments } = lex(text);
  const twins = [], rest = [];
  // where what's outside every function, and not yet kept, starts
  let from = 0;
  const piece = (a, b, pre = false) => {
    const found = kept.slice(a, b).replace(/\s+/g, ' ').trim();
    if (found) rest.push({ text: found, pre });
  };
  // the function whose body is being read, and where its first word is
  let open = null;
  // where the statement being read started: after the last ; or } outside every { }, or the last line for the preprocessor
  let depth = 0, start = 0;
  for (let i = 0; i < code.length; i++) {
    const c = code[i];
    if (c === '#' && /^[ \t]*$/.test(code.slice(code.lastIndexOf('\n', i) + 1, i))) {
      // a line for the preprocessor, with the lines it carries on to
      const line = i;
      while (i < code.length && !(code[i] === '\n' && code[i - 1] !== '\\')) i++;
      if (!depth) {
        const again = given ? null : takenAgain(text, comments, line, kept.slice(line, i), shifts, console);
        if (again) twins.push(again);
        piece(from, line);
        piece(line, i, true);
        from = i;
        start = i;
      }
    } else if (c === '}') {
      depth--;
      if (!depth) {
        if (open) {
          open.twin.code = kept.slice(open.from, i + 1).replace(/\s+/g, ' ');
          from = i + 1;
        }
        open = null;
        start = i + 1;
      }
    } else if (c === ';' && !depth) {
      piece(from, i + 1);
      from = i + 1;
      start = i + 1;
    } else if (c === '{' && !depth++) {
      // a function's body: before it, a name and what it's given in ( )
      const m = /([A-Za-z_]\w*)\s*\(([^()]|\([^()]*\))*\)\s*$/.exec(code.slice(start, i));
      if (!m || ['if', 'while', 'for', 'switch'].includes(m[1])) continue;
      const first = start + code.slice(start, i).search(/\S/);
      // the comment that ends on the line above where it starts, and the // lines right above that one
      const above = [];
      for (let at = first, k = comments.length - 1; k >= 0; k--) {
        const comment = comments[k];
        if (comment.to > at || comment.from < start) continue;
        if (!/^[ \t]*\n?[ \t]*$/.test(text.slice(comment.to, at))) break;
        above.unshift(comment.text);
        if (!comment.text.startsWith('//')) break;
        at = comment.from;
      }
      const name = m[1];
      // on the PlayStation 2 a comment can name a function of another program of the disc, or a vector unit's, by its
      // key, and on the Nintendo DS one of the ARM7's program or of an overlay
      const keyed = !given && (console === 'ps2' || console === 'nds') ? keyIn(above.join('\n')) : null;
      const address = given ? given.get(name) ?? null : keyed ? null : addressIn(above.join('\n'), shifts, console) ?? addressIn(name, shifts, console) ?? namedBase(above.join('\n'), name, console);
      const through = given || address === null ? null : throughIn(above.join('\n'), shifts, console, address);
      // dp:unaligned in the comment: a twin of code that reads or writes where no halfword or word starts, on purpose,
      // whose calls the function check compares as the processor ran them (twin.mjs)
      const unaligned = /\bdp:unaligned\b/.test(above.join('\n'));
      // dp:registers and C in the comment: how a hand-written routine takes and gives in registers no C function
      // uses, as `r3 = chk_adr_r2((const void *)r2) ? r3 : 0`, which the function check works out and compares (#1710)
      const registers = registersIn(above.join('\n'));
      // dp:run and a number of bytes in the comment: a twin of the original's routine of that length from its start,
      // which the code map may hold as several functions, as a shared library's twin, which names no address, says it
      // (throughOf)
      const runBytes = Number(/\bdp:run\s+(\d+)\b/.exec(above.join('\n'))?.[1] ?? 0);
      twins.push({ name, address, ...(keyed ? { keyed } : {}), ...(through === null ? {} : { through }), ...(runBytes ? { runBytes } : {}), ...(unaligned ? { unaligned } : {}), ...(registers ? { registers } : {}), line: text.slice(0, start + m.index).split('\n').length, own: /\bstatic\b/.test(code.slice(start, start + m.index)), code: '' });
      open = { twin: twins.at(-1), from: first };
      piece(from, first);
      from = first;
    }
  }
  if (!open) piece(from, code.length);
  return { functions: twins, rest };
}

/** A folder's C, as the folders of names and bytes the preprocessor is given. */
export function filesIn(folder) {
  const files = {};
  for (const entry of readdirSync(folder, { withFileTypes: true })) {
    if (entry.isDirectory()) {
      if (!entry.name.startsWith('.') && entry.name !== 'node_modules' && entry.name !== 'proof') files[entry.name] = filesIn(join(folder, entry.name));
    } else if (/\.(c|h|inc)$/.test(entry.name)) files[entry.name] = readFileSync(join(folder, entry.name));
  }
  return files;
}

/**
 * What a file that takes a shared library a second time (takenAgain) is built from, as { files, includes }: the
 * library's C is outside the game's folder, so the preprocessor finds it in one beside the game's own.
 * @param {string} root the folder the file is built from
 * @param {{ files: object, includes: string[] }} own what its other files are built from
 * @param {{ folder: string, files: object }[]} libraries each shared library's folder, and its C as filesIn gives it
 */
export const withLibraries = (root, { files, includes }, libraries) => ({
  files: { ...files, 'shared libraries': Object.fromEntries(libraries.map(each => [basename(each.folder), each.files])) },
  includes: [...includes, ...libraries.map(each => join(root, 'shared libraries', basename(each.folder)))],
});

// The file as the compiler reads it, with every #include and #define done. The console's compiler has no preprocessor
// of its own, and the one a computer has isn't the same everywhere, so this is the one `npm ci` brings, clang's, told
// to define nothing of its own. With `lines`, it keeps the markers saying which file and line each line comes from, so
// the compiler's debugging lines are the source's own (stack.mjs).
export async function preprocess(file, root, includes, { lines = false, files = null } = {}) {
  const { runClang } = await loadClang();
  const inRoot = path => relative(root, path).split(sep).join('/') || '.';
  let said = '';
  const stderr = bytes => { if (bytes) said += Buffer.from(bytes).toString('utf8'); };
  const args = ['clang', '-E', ...(lines ? [] : ['-P']), '-undef', '-nostdinc', '-w', `-D${DEFINE}`, ...includes.flatMap(folder => ['-I', inRoot(folder)]), '-o', 'out.i', inRoot(file)];
  let made;
  try {
    made = await runClang(args, files ?? filesIn(root), { stdout: stderr, stderr });
  } catch (error) {
    throw new Error(said.trim() || String(error.message ?? error).trim());
  }
  if (!made?.['out.i']) throw new Error(said.trim() || 'the preprocessor wrote nothing.');
  return Buffer.from(made['out.i']);
}

const MATCH_CACHE_DIR = join(LOCAL, 'match', 'cache');
const MATCH_CACHE_DAYS = 14;
let matchCachePruned = false;

function runCompilerAsync(bin, args) {
  return new Promise(resolve => {
    const child = spawn(bin, args, { stdio: ['ignore', 'pipe', 'pipe'] });
    const out = [], err = [];
    child.stdout.on('data', chunk => out.push(chunk));
    child.stderr.on('data', chunk => err.push(chunk));
    child.on('error', error => resolve({ error, status: 1, stdout: '', stderr: '' }));
    child.on('close', status => resolve({
      error: null,
      status: status ?? 1,
      stdout: Buffer.concat(out).toString('utf8'),
      stderr: Buffer.concat(err).toString('utf8'),
    }));
  });
}

function writeMatchCache(file, assembly) {
  try {
    mkdirSync(MATCH_CACHE_DIR, { recursive: true });
    const part = `${file}.${process.pid}.${Math.random().toString(16).slice(2)}.part`;
    writeFileSync(part, assembly);
    renameSync(part, file);
    if (!matchCachePruned) {
      matchCachePruned = true;
      const old = Date.now() - MATCH_CACHE_DAYS * 24 * 3600 * 1000;
      for (const name of readdirSync(MATCH_CACHE_DIR)) {
        try {
          if (statSync(join(MATCH_CACHE_DIR, name)).mtimeMs < old) rmSync(join(MATCH_CACHE_DIR, name), { force: true });
        } catch {}
      }
    }
  } catch {}
}

/**
 * Builds `file` with the console's compiler, as match does, in `work` (<work>.i and <work>.s), and assembles what it
 * wrote: { made, assembly }, `made` as the tools' assembler gives it (thumb.mjs), or { error }, what went wrong.
 */
export async function compileFile(given) {
  return inOwnFolder(given.work, work => compileIn({ ...given, work }));
}

async function compileIn({ file, root = dirname(file), includes = [dirname(file)], compiler, work, files = null }) {
  let preprocessed;
  try {
    preprocessed = await preprocess(file, root, includes, { files });
  } catch (error) {
    return { error: error.message };
  }
  writeFileSync(`${work}.i`, preprocessed);
  const bin = compilerPath(compiler.name);
  let cacheFile = null;
  try {
    const st = statSync(bin);
    const key = createHash('sha1')
      .update(JSON.stringify(['own folder', compiler.name, compiler.flags, st.size, Math.trunc(st.mtimeMs)]))
      .update('\0')
      .update(preprocessed)
      .digest('hex');
    cacheFile = join(MATCH_CACHE_DIR, `${key}.s`);
  } catch {}
  let assembly;
  if (cacheFile && existsSync(cacheFile)) {
    assembly = readFileSync(cacheFile, 'utf8');
    writeFileSync(`${work}.s`, assembly);
  } else {
    // -fhex-asm: numbers in the assembly as the reader writes them
    const cc = await runCompilerAsync(bin, [...compiler.flags, '-fhex-asm', '-o', `${work}.s`, `${work}.i`]);
    if (cc.error) return { error: `${compiler.name} didn't run: ${cc.error.message}` };
    if (cc.status !== 0) {
      // the compiler names each function as it goes, and the file it was given, which is the built one: what it says is
      // wrong is on the lines with a line number
      const said = (cc.stderr || cc.stdout).split('\n').map(line => line.trim()).filter(Boolean);
      const wrong = said.filter(line => /:\d+:/.test(line));
      return { error: (wrong.length ? wrong : said).join('\n').replaceAll(`${work}.i`, basename(file)) };
    }
    assembly = readFileSync(`${work}.s`, 'utf8');
    if (cacheFile) writeMatchCache(cacheFile, assembly);
  }
  try {
    return { made: assemble(assembly), assembly };
  } catch (error) {
    return { error: error.message };
  }
}

/**
 * Builds `file` and compares each function it defines with the original's.
 *   root, includes: the folder the file's C is in, and the folders it includes from
 *   compiler: { name, flags }, as readCompiler gives it
 *   work: the folder for what's built, <work>.i and <work>.s
 *   addressOf(name): the address in the original of a name the file doesn't define, as its code keeps it (odd for a
 *     Thumb function), or null
 *   sizeOf(address): how long the code map says the function there is, or null when none starts there
 *   runOf(address, through): for a twin of a run (throughIn), the code map's functions it's the twin of, as runIn
 *     gives them, or null
 *   runEnd(address, bytes): for a twin that names its run by its length, `dp:run`, as a shared library's does, the
 *     address of the run's last function, as throughOf gives it, or null
 *   original(address, bytes): that many of the original's bytes from there, as a Buffer, and with `lines` what the
 *     reader says of each halfword
 *   shifts: how far the labels' release is from the copy (portmap.mjs)
 *   given: for a file of a shared library, where the copy has each of its twins, as twinsIn takes it
 * Answers { functions: [{ name, address, line, same, bytes, differing, first, longer, missing, ours, theirs, made, calls }],
 * unknown }, where `missing` is the names in a function with no address and `unknown` every such name, `made` the
 * function's bytes as built, with every address filled in, and `calls` the addresses its calls go to; or { error } when
 * the file didn't build, with what the compiler said.
 */
export async function matchFile({ file, root = dirname(file), includes = [dirname(file)], compiler, work, addressOf, sizeOf, runOf = () => null, runEnd = () => null, original, shifts = [], given = null, files = null }) {
  const built = await compileFile({ file, root, includes, compiler, work, files });
  if (built.error) return built;
  const { made, assembly } = built;
  const code = made.sections['.text'].bytes, madeBy = made.sections['.text'].lines, lines = assembly.split(/\r?\n/);
  const twins = new Map(twinsIn(readFileSync(file, 'utf8'), shifts, given).map(twin => [twin.name, twin]));
  // the last function of a twin's run: as its comment names it, or as long as its dp:run says
  const throughOfTwin = twin => twin?.through ?? (twin?.runBytes && twin.address !== null ? runEnd(twin.address, twin.runBytes) : null) ?? null;

  // the functions the file defines, in the order they sit in its code, each up to the next
  const functions = [...made.symbols].filter(([, symbol]) => symbol.section === '.text' && symbol.function)
    .map(([name, symbol]) => ({ name, at: symbol.at, address: twins.get(name)?.address ?? null, through: throughOfTwin(twins.get(name)), line: twins.get(name)?.line ?? null, missing: new Set(), calls: [] }))
    .sort((a, b) => a.at - b.at);
  functions.forEach((f, i) => {
    f.until = functions[i + 1]?.at ?? code.length;
    f.length = made.sizes.get(f.name) ?? f.until - f.at;
  });
  const owner = at => functions.find(f => at >= f.at && at < f.until);

  // each place a linker would fill in, with the name's address in the original
  const unknown = new Set();
  for (const { section, at, kind, name, addend } of made.relocations) {
    if (section !== '.text') continue;
    const inside = owner(at);
    if (!inside || inside.address === null) continue;
    const symbol = name && made.symbols.get(name);
    let target = null;
    if (symbol?.section === '.text') {
      // a place in this file's own code is where the original has the function it's in
      const place = symbol.function ? symbol.at : symbol.at + addend, of = owner(place);
      if (of && of.address !== null) target = of.address + (place - of.at) + (symbol.function ? addend + (kind === 'word' ? 1 : 0) : 0);
    } else if (name) {
      const address = addressOf(name);
      if (address !== null) target = address + addend;
    }
    if (target === null) {
      unknown.add(name);
      inside.missing.add(name);
    } else if (kind === 'word') code.writeUInt32LE(target >>> 0, at);
    else if (kind === 'arm-branch') {
      // an ARM branch: how far it is from the instruction two on, in words, in the instruction's low 24 bits (#1721)
      const offset = (target & ~1) - (inside.address + (at - inside.at) + 8);
      if (offset < -0x2000000 || offset >= 0x2000000) inside.missing.add(name);
      else inside.calls.push(target & ~1);
      code.writeUInt32LE((code.readUInt32LE(at) & 0xFF000000 | (offset >> 2 & 0xFFFFFF)) >>> 0, at);
    } else {
      // a call: how far it is from the instruction after next, in the two halves of the instruction
      const offset = (target & ~1) - (inside.address + (at - inside.at) + 4);
      if (offset < -0x400000 || offset >= 0x400000) inside.missing.add(name);
      else inside.calls.push(target & ~1);
      code.writeUInt16LE(0xF000 | ((offset >> 12) & 0x7FF), at);
      code.writeUInt16LE(0xF800 | ((offset >> 1) & 0x7FF), at + 2);
    }
  }

  for (const f of functions) {
    f.missing = [...f.missing];
    // its bytes, with every address filled in, for the whole cartridge rebuilt (../lib/rebuild.mjs)
    f.made = Buffer.from(code.subarray(f.at, f.at + f.length));
    if (f.address === null) continue;
    // a twin of a run is compared with all of the run's functions together, as long as they are
    f.run = f.through === null ? null : runOf(f.address, f.through);
    // in the console's memory, only what the cartridge keeps packed can be compared, which the code map names (sizeOf)
    if (f.address < CARTRIDGE && !f.run && sizeOf(f.address) === null) {
      f.elsewhere = true;
      continue;
    }
    const mapped = f.run ? runSize(f.run) : f.through === null ? sizeOf(f.address) : null;
    f.mapped = mapped !== null;
    const theirs = original(f.address, Math.max(f.length, mapped ?? 0));
    // how long the original's is: as the code map has it, less the zeros that line up the function after it
    let length = mapped ?? f.length;
    if (length > f.length && theirs.bytes.subarray(f.length, length).every(byte => byte === 0)) length = f.length;
    f.bytes = mapped ?? f.length;
    f.longer = f.length - length;
    f.differing = 0;
    f.first = -1;
    f.halfwords = Math.max(f.length, length) / 2;
    f.ours = [];
    f.theirs = [];
    for (let i = 0; i < f.halfwords; i++) {
      const mine = i * 2 < f.length ? code.readUInt16LE(f.at + i * 2) : null;
      const its = i * 2 + 1 < theirs.bytes.length ? theirs.bytes.readUInt16LE(i * 2) : null;
      f.ours.push({ value: mine, text: mine === null ? '' : (lines[madeBy[f.at + i * 2] - 1] ?? '').trim().replace(/\s+/g, ' ') });
      f.theirs.push({ value: its, text: theirs.lines?.[i] ?? '' });
      if (mine !== its) {
        f.differing++;
        if (f.first < 0) f.first = i * 2;
      }
    }
    f.same = f.differing === 0 && !f.missing.length;
  }
  return { functions, unknown: [...unknown] };
}

// The console's stack in a Game Boy Advance Dreamport made the stricter way (kit/gba/c/stack.h, tools/README.md, The
// console's stack). A function proven by the same bytes is, in agbcc's assembly of its C, the original's own code, so
// that assembly says what the original leaves on the stack: what each function's start pushes, where its locals are,
// and, at each call, what the registers it saves for its caller hold, as the C's own constants, names' addresses and
// parameters. This reads that assembly (stack-map.mjs) and writes a copy of each of the game's C files for the build,
// with the kit's stack calls added: each such function's start and return, each call's return address and registers,
// and its stack locals at the console's own addresses. Nothing comes from the game: what the C can't give is a gap,
// and each is listed.
//
// Four rules say more than a register's own arithmetic does, each only where it's certain:
// - A call through a pointer, which the compiler writes as `bl _call_via_rN`, comes back to the instruction after
//   it like any call, with its registers as known, and the function it reaches enters as any does.
// - A value that is a pointer in the C (a name's address, a pointer parameter, a pointer local) goes on the stack
//   as gba_stack_address gives it, so a game that keeps some of the console's memory elsewhere says where the
//   console has it.
// - A register holds a local where the compiler's debugging records keep that local in it, the C sets the local only
//   with = and never takes its address, the local is used at the call or after it, so it's alive there, and every
//   instruction that can have written the register last before the call is on one of those assignments' lines, with
//   the call on another line (#2216). A local of one or two bytes is none of them: agbcc's debugging records give no
//   register for it. A register one load from memory wrote last on every path holds the field the C reads on that
//   load's line through a name, where the load's address is certainly that field's (fieldRead), and the copy reads the
//   field again right after that statement (#2218), or after an if that leaves where its test fails (#2241).
// - A function that isn't proven by the same bytes but starts as the original's does (`match` keeps which, in
//   proofs.json's "starts") saves what the original's saves, so its pushes are written, and the registers it doesn't
//   save reach the functions it calls as its caller left them. Its own registers, its locals and where its calls go
//   back to are left out, as the code after its start isn't proven.
//
// A routine the original has in hand-written assembly, whose twin is C, has no compiler to give its frame back, also
// when the twin's assembly for the console's build is proven by the same bytes (#1726): a shared library keeps such routines in a table (library.json's "frames"), their assembly as a
// decompilation writes it, which stack-map.mjs reads (routineMap), and the twin's frame is the routine's
// (routineFrame): its stores to the stack written at the points of its C the table pairs with the routine's.
//
// A copy takes clang writing the file's whole syntax tree, and a version has dozens or hundreds of files, so each copy is
// kept from one run to the next (stackedCopy, #2070): it's made again only when something it's made from changes, and
// what that is, is all in its key. When in doubt it's made again. Those to make are made several at once, on threads
// that share one compiler and what a version's copies are all made from (openStacks, #2666).

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Worker } from 'node:worker_threads';
import { filesIn, preprocess } from './match.mjs';
import { buildCompilers, compilerPath, isCompilerBuilt } from './agbcc.mjs';
import { withBuildTools } from './build.mjs';
import { routineMap, stackMap } from './stack-map.mjs';
import { loadClang } from '../lib/clang.mjs';
import { buildJobs } from '../lib/jobs.mjs';
import { inOwnFolder } from '../lib/own-build.mjs';
import { isTwinsHeaderPath, scopedTwinsHeader } from '../lib/twins.mjs';

const REGISTER = { r0: 0, r1: 1, r2: 2, r3: 3, r4: 4, r5: 5, r6: 6, r7: 7, r8: 8, r9: 9, r10: 10, r11: 11, ip: 12, r12: 12, lr: 14 };
const hex = n => `0x${(n >>> 0).toString(16).toUpperCase()}u`;

/** agbcc's stack map of `file`'s C, as the console's compiler builds it, with debugging lines: { functions }, or
 *  { error }. `includes` are the folders it includes from, `work` where its files go, and `files` the root's, as
 *  filesIn gives them, for a caller that has them. */
export async function stackOfFile({ file, root, includes, compiler, work, keeps = new Map(), files = null }) {
  let preprocessed;
  try {
    preprocessed = await preprocess(file, root, includes, { lines: true, files });
  } catch (error) {
    return { error: error.message };
  }
  const lines = await inOwnFolder(work, own => {
    writeFileSync(`${own}.i`, preprocessed);
    const cc = spawnSync(compilerPath(compiler.name), [...compiler.flags, '-g', '-fhex-asm', '-o', `${own}.s`, `${own}.i`], { encoding: 'utf8' });
    return cc.error || cc.status !== 0 ? null : readFileSync(`${own}.s`, 'utf8');
  });
  if (lines === null) return { error: `${compiler.name} didn't build ${basename(file)} with its debugging lines.` };
  return stackMap(lines, { keeps });
}

// --- clang's syntax tree of a file, with every place in it as an offset in the file it's in

/** Clang's tree of `file` (a path inside `root`) as JSON, read with `args`, the build's own flags and folders. One
 *  clang can't read throws what clang said of it (#2240). */
export async function syntaxOf(file, root, args, filesTree) {
  const { runClang } = await loadClang(), out = [];
  let said = '';
  // the tree's bytes, read as text once they're all here, as a piece of it can end in the middle of a letter
  const sink = bytes => { if (bytes) out.push(Buffer.from(bytes)); };
  const errors = bytes => { if (bytes) said += Buffer.from(bytes).toString('utf8'); };
  try {
    await runClang(['clang', ...args, '-fsyntax-only', '-Xclang', '-ast-dump=json', relative(root, file).split('\\').join('/')], filesTree, { stdout: sink, stderr: errors });
  } catch (error) {
    // what clang said, which is all that tells a file it can't read from any other
    throw new Error(`Clang didn't read ${basename(file)}:\n${said.trim() || error.message}`);
  }
  return JSON.parse(Buffer.concat(out).toString('utf8'));
}

// Clang writes a place's file only where it differs from the last place written, in the order it writes them, so
// this walks the tree in that order and gives each node's range in the file it's in, or null where a macro made it.
function placed(tree) {
  let file = null;
  // a place as { file, offset, end, macro }: one a macro made is where its use is written, in the file that uses it,
  // and one a macro's argument made says where that argument is written too (`argument`)
  const at = place => {
    if (!place) return null;
    if (place.spellingLoc || place.expansionLoc) {
      // clang writes the spelling first, then the use, each file only where it changes
      if (place.spellingLoc?.file) file = place.spellingLoc.file;
      const spelled = place.spellingLoc?.offset === undefined ? null : { file, offset: place.spellingLoc.offset };
      if (place.expansionLoc?.file) file = place.expansionLoc.file;
      const use = place.expansionLoc;
      return use?.offset === undefined ? null : { file, offset: use.offset, end: use.offset + (use.tokLen ?? 0), macro: true, argument: use.isMacroArgExpansion ? spelled : null };
    }
    if (place.file) file = place.file;
    return place.offset === undefined ? null : { file, offset: place.offset, end: place.offset + (place.tokLen ?? 0), macro: false };
  };
  const walk = node => {
    if (!node || typeof node !== 'object') return;
    const loc = at(node.loc), begin = at(node.range?.begin), end = at(node.range?.end);
    // `place` is text the file itself holds; `written`, also text that holds a macro's whole use
    const both = begin && end && begin.file === end.file;
    node.place = both && !begin.macro && !end.macro ? { file: begin.file, begin: begin.offset, end: end.end } : null;
    node.written = both ? { file: begin.file, begin: begin.offset, end: end.end, endsInMacro: end.macro } : null;
    // where a macro's argument that made the whole node is written, as a name handed to a macro is
    node.argument = begin?.argument && end?.argument?.file === begin.argument.file ? begin.argument : null;
    node.name_at = loc;
    for (const inner of node.inner ?? []) walk(inner);
  };
  walk(tree);
  return tree;
}

const kids = node => node.inner ?? [];
function* everything(node) {
  yield node;
  for (const inner of kids(node)) yield* everything(inner);
}

// the function a call names, through casts and brackets, or null for one through a value
function calleeName(call) {
  let node = kids(call)[0];
  while (node && (node.kind === 'ImplicitCastExpr' || node.kind === 'ParenExpr')) node = kids(node)[0];
  return node?.kind === 'DeclRefExpr' && node.referencedDecl?.kind === 'FunctionDecl' ? node.referencedDecl.name : null;
}

// the line `offset` is on in `text`
const lineOf = (text, offset) => text.slice(0, offset).split('\n').length;

// whether a declaration's type is a pointer in C, an array among them, as a pointer is what its name gives
const isPointer = decl => /(\*|\])\s*(const|volatile|restrict|\s)*$|\(\*/.test(decl?.type?.desugaredQualType ?? decl?.type?.qualType ?? '');
const bare = node => {
  while (node && (node.kind === 'ParenExpr' || node.kind === 'ImplicitCastExpr')) node = kids(node)[0];
  return node;
};

// The locals of a function's body that a register can be taken to hold: for each register the debugging records keep
// a four-byte local in, the local's name and its declaration's id in the tree, whether it's a pointer, the lines of
// each place the C assigns it, the stretch of the file where its name is the local, from its declaration to the end of
// its block, and where it's used.
function heldLocals(body, info, text, file, fn = null) {
  const held = new Map(), all = [...everything(body)];
  for (const { name, reg, bytes } of info.registers ?? []) {
    if (bytes !== 4 || info.registers.filter(r => r.name === name).length !== 1 || info.params.some(p => p.name === name)) continue;
    const decls = all.filter(node => node.kind === 'VarDecl' && node.name === name);
    if (decls.length !== 1) continue;
    const decl = decls[0];
    const declared = all.find(node => node.kind === 'DeclStmt' && kids(node).includes(decl));
    const block = all.find(node => node.kind === 'CompoundStmt' && kids(node).includes(declared));
    if (!declared?.written || declared.written.file !== file || !block?.written || block.written.file !== file) continue;
    const isIt = node => bare(node)?.kind === 'DeclRefExpr' && bare(node).referencedDecl?.id === decl.id;
    // every place that can change it: its declaration's own value, an assignment, and anything that takes its address
    const places = kids(decl).length ? [all.find(node => node.kind === 'DeclStmt' && kids(node).includes(decl))] : [];
    let certain = true;
    for (const node of all) {
      if (node.kind === 'BinaryOperator' && node.opcode === '=' && isIt(kids(node)[0])) places.push(node);
      else if (node.kind === 'CompoundAssignOperator' && isIt(kids(node)[0])) certain = false;
      else if (node.kind === 'UnaryOperator' && ['++', '--', '&'].includes(node.opcode) && isIt(kids(node)[0])) certain = false;
    }
    // set in more than one place with = alone, as a script set where it starts and again where it restarts (#2216),
    // the register holds its value where every instruction that can have written it last is on one of those places'
    // lines, as for a parameter (#2117). An assignment that ends in a macro's use counts where the use's closing
    // bracket was found
    const at = places.map(place => place?.written);
    if (!certain || !at.length || at.some(each => !each || each.file !== file || (each.endsInMacro && !each.closed))) continue;
    if (!held.has(reg)) held.set(reg, []);
    const uses = all.filter(node => node.kind === 'DeclRefExpr' && node.referencedDecl?.id === decl.id).map(ref => ref.written?.begin ?? ref.name_at?.offset).filter(at => at !== undefined);
    held.get(reg).push({ name, id: decl.id, pointer: isPointer(decl), lines: at.map(each => ({ from: lineOf(text, each.begin), to: lineOf(text, each.end) })), scope: { begin: declared.written.end, end: block.written.end }, uses });
  }
  // A parameter the debugging records keep in one register all through, which the C sets with = and nothing else, as
  // `if (rot == NULL) rot = &own;` does (#2117): the register holds its value wherever every instruction that can
  // have written it last is on the function's opening lines, where the parameter is moved there, or on one of those
  // assignments' lines.
  const opening = fn?.written && body.written && fn.written.file === file ? { from: lineOf(text, fn.written.begin), to: lineOf(text, body.written.begin) } : null;
  for (const param of info.params ?? []) {
    if (!opening || param.bytes !== 4 || !param.location?.reg) continue;
    const decl = kids(fn).find(node => node.kind === 'ParmVarDecl' && node.name === param.name);
    if (!decl) continue;
    const isIt = node => bare(node)?.kind === 'DeclRefExpr' && bare(node).referencedDecl?.id === decl.id;
    const places = [];
    let certain = true;
    for (const node of all) {
      if (node.kind === 'BinaryOperator' && node.opcode === '=' && isIt(kids(node)[0])) places.push(node.written);
      else if (node.kind === 'CompoundAssignOperator' && isIt(kids(node)[0])) certain = false;
      else if (node.kind === 'UnaryOperator' && ['++', '--', '&'].includes(node.opcode) && isIt(kids(node)[0])) certain = false;
    }
    if (!certain || !places.length || places.some(at => !at || at.file !== file || (at.endsInMacro && !at.closed))) continue;
    const reg = param.location.reg;
    if (!held.has(reg)) held.set(reg, []);
    const uses = all.filter(node => node.kind === 'DeclRefExpr' && node.referencedDecl?.id === decl.id).map(ref => ref.written?.begin ?? ref.name_at?.offset).filter(at => at !== undefined);
    held.get(reg).push({ name: param.name, id: decl.id, pointer: isPointer(decl), lines: [opening, ...places.map(at => ({ from: lineOf(text, at.begin), to: lineOf(text, at.end) }))], scope: { begin: body.written.begin, end: body.written.end }, uses });
  }
  return held;
}

// A local the debugging records keep in the frame that the console's compiler stores there only on some of the lines
// that set it (#2224): where the value it's set to is read once, with no call between, reload keeps it in a register
// and never writes the frame's word, which keeps what was there before. It's a word or less, never an array or a
// struct, its address is never taken, it's set only with =, a compound assignment or ++ and -- before it, each in
// the file's own text, and every store the compiled code makes to its word is on a line of one of those, while one of
// them has none. Gives the places that set it whose lines have a store and whether its declaration's value is one of
// them, or null where the frame's word holds it all through, as each place that sets it stores it there.
function partlyStored(decl, local, body, info, text, file) {
  const type = decl.type?.desugaredQualType ?? decl.type?.qualType ?? '';
  if (!local.bytes || local.bytes > 4 || /[[\]]|\b(struct|union)\b/.test(type)) return null;
  const all = [...everything(body)];
  const isIt = node => bare(node)?.kind === 'DeclRefExpr' && bare(node).referencedDecl?.id === decl.id;
  const sets = [];
  for (const node of all) {
    if (((node.kind === 'BinaryOperator' && node.opcode === '=') || node.kind === 'CompoundAssignOperator') && isIt(kids(node)[0])) sets.push(node);
    else if (node.kind === 'UnaryOperator' && isIt(kids(node)[0])) {
      if (node.opcode === '&' || node.isPostfix) return null;
      if (['++', '--'].includes(node.opcode)) sets.push(node);
    }
  }
  const declared = kids(decl).length ? all.find(node => node.kind === 'DeclStmt' && kids(node).includes(decl)) : null;
  const places = [...(declared ? [declared] : []), ...sets];
  if (places.some(node => !node.place || node.place.file !== file)) return null;
  const on = (line, node) => line >= lineOf(text, node.place.begin) && line <= lineOf(text, node.place.end);
  const stores = (info.stores ?? []).filter(s => s.fbreg !== null && s.fbreg < local.fbreg + local.bytes && s.fbreg + s.bytes > local.fbreg);
  if (stores.some(s => (s.file && s.file.split('/').pop() !== file.split('/').pop()) || !places.some(node => on(s.line, node)))) return null;
  const stored = node => stores.some(s => on(s.line, node));
  if (places.every(stored)) return null;
  return { sets: sets.filter(stored), init: declared ? stored(declared) : false };
}

// What a statement may hold for the copy to read a field again right after it, as the statement read it: no call, no
// assignment but its own, nothing that runs only some of the time, so a load in it runs each time the statement does
// and nothing the statement does can change what the load read.
const PLAIN = new Set(['DeclStmt', 'VarDecl', 'ImplicitCastExpr', 'CStyleCastExpr', 'ParenExpr', 'DeclRefExpr', 'MemberExpr', 'IntegerLiteral', 'CharacterLiteral', 'ArraySubscriptExpr', 'UnaryExprOrTypeTraitExpr', 'ConstantExpr', 'UnaryOperator', 'BinaryOperator']);

// The return an if with no else holds, alone or in a block of its own, or null: the code after such an if runs only
// where its test let it through (#2241).
const leaving = s => {
  if (s.kind !== 'IfStmt' || s.hasElse || kids(s).length !== 2) return null;
  const then = kids(s)[1], back = then.kind === 'CompoundStmt' && kids(then).length === 1 ? kids(then)[0] : then;
  return back.kind === 'ReturnStmt' ? back : null;
};

/**
 * The C that reads again what a register holds at a call, where the one load that wrote it last on every path
 * (stack-map.mjs, a call's `loads`) is the C's read of a field through a plain name (#2218), as `hookRail =
 * TASK_DATA(t);` reads a task's 16-bit `data`: { at, code, pointer, key }, `code` read where the statement ends, at
 * `at`, or null. Certain only where all of these hold:
 * - the load's line is in one statement, directly in a block, with nothing else on its lines: a declaration or
 *   `local = ...;`, or an if with no else that only gives back something (#2241), as `if (!BOXES_MEET_Y(...)) {
 *   return FALSE; }` reads the player's place, whose code after it runs only where its test let it through;
 * - the statement holds only what PLAIN allows, and && and || only in an if's test: it writes no memory, as the local
 *   it sets, if any, never has its address taken;
 * - one field matches the load, of all the statement reads, or of all an if's test reads: the field, as the console's
 *   compiler lays it out, is the load's size and signedness, not a bit-field, and through a name the statement doesn't
 *   set or declare, a global, a parameter or a local, written in the file itself or as a macro's argument, and one read
 *   of it is in no right side of an && or ||, so it runs each time the statement does;
 * - the load's address is that field's, by the register it read through: a name's address with a number added for a
 *   struct the file names (`.`), a parameter as it arrived with a number added, for one the C never changes (`->`),
 *   or, for a pointer, what one load of the word at the pointer's own address in the same statement gave, or a register
 *   that holds the local or parameter (heldLocals) on every path.
 * The copy reads the field again right after the statement, with nothing between, so it reads what the load read.
 */
function fieldRead({ load, fn, body, info, map, tree, text, file, held, lines }) {
  const same = at => !!at && at.split('/').pop() === file.split('/').pop();
  const value = load?.base.value;
  if (!load || !same(load.file) || !value || value.sp !== undefined || value.const !== undefined) return null;
  const all = [...everything(body)];
  // the statement the load's line is in, and where it ends, after its semicolon or its block
  const found = [];
  for (const block of all.filter(node => node.kind === 'CompoundStmt')) {
    for (const s of kids(block)) {
      const w = s.written;
      if ((s.kind !== 'DeclStmt' && !(s.kind === 'BinaryOperator' && s.opcode === '=') && !leaving(s)) || !w || w.file !== file || (w.endsInMacro && !w.closed)) continue;
      let end = w.end;
      if (s.kind === 'BinaryOperator' || (s.kind === 'IfStmt' && kids(s)[1].kind === 'ReturnStmt')) {
        while (/\s/.test(text[end] ?? '')) end++;
        if (text[end++] !== ';') continue;
      }
      const from = lines.at(w.begin), to = lines.at(end - 1);
      if (load.line >= from && load.line <= to) found.push({ s, begin: w.begin, end, from, to });
    }
  }
  if (found.length !== 1) return null;
  const { s, begin, end, from, to } = found[0];
  const inside = new Set(everything(s));
  // nothing else on its lines, but what's around it
  const first = lines.start(from), last = lines.start(to + 1);
  for (const node of all) {
    const w = node.written;
    if (inside.has(node) || !w || w.file !== file || (w.begin <= begin && w.end >= end)) continue;
    if (w.begin < last && w.end > first) return null;
  }
  // an if's test, and what it gives back where it leaves, which the code after it never runs
  const test = s.kind === 'IfStmt' ? new Set(everything(kids(s)[0])) : inside;
  const shape = s.kind === 'IfStmt' ? new Set([s, kids(s)[1], leaving(s)]) : new Set();
  for (const node of inside) {
    if (shape.has(node)) continue;
    if (!PLAIN.has(node.kind) || /\bvolatile\b/.test(`${node.type?.qualType ?? ''} ${node.type?.desugaredQualType ?? ''}`)) return null;
    // && and || only in an if's test, where what they skip writes nothing either
    const logical = node.kind === 'BinaryOperator' && ['&&', '||'].includes(node.opcode);
    if ((node.kind === 'UnaryOperator' && ['++', '--'].includes(node.opcode)) || (logical && !test.has(node)) || (node.kind === 'BinaryOperator' && node.opcode === '=' && node !== s)) return null;
    if (node.kind === 'VarDecl' && node.storageClass) return null;
  }
  // what in the test runs only some of the times it does: the right side of an && or ||
  const sometimes = new Set();
  for (const node of test) if (node.kind === 'BinaryOperator' && ['&&', '||'].includes(node.opcode)) for (const each of everything(kids(node)[1])) sometimes.add(each);
  const isIt = (node, id) => bare(node)?.kind === 'DeclRefExpr' && bare(node).referencedDecl?.id === id;
  const changes = id => all.some(node => ((node.kind === 'BinaryOperator' && node.opcode === '=') || node.kind === 'CompoundAssignOperator') ? isIt(kids(node)[0], id) : node.kind === 'UnaryOperator' && ['++', '--', '&'].includes(node.opcode) && isIt(kids(node)[0], id));
  // the local it sets, which only it can change, as its address is never taken
  let set = null;
  if (s.kind === 'BinaryOperator') {
    const target = bare(kids(s)[0]), decl = target?.kind === 'DeclRefExpr' ? all.find(node => node.kind === 'VarDecl' && node.id === target.referencedDecl?.id) : null;
    if (!decl || decl.storageClass || all.some(node => node.kind === 'UnaryOperator' && node.opcode === '&' && isIt(kids(node)[0], decl.id))) return null;
    set = decl.id;
  }
  const declared = new Set([...inside].filter(node => node.kind === 'VarDecl').map(node => node.name));
  const globals = new Set(kids(tree).filter(node => node.kind === 'VarDecl').map(node => node.id));
  const params = new Set(kids(fn).filter(node => node.kind === 'ParmVarDecl').map(node => node.id));
  const reads = [];
  for (const node of test) {
    if (node.kind !== 'ImplicitCastExpr' || node.castKind !== 'LValueToRValue') continue;
    let member = kids(node)[0];
    while (member?.kind === 'ParenExpr') member = kids(member)[0];
    if (member?.kind !== 'MemberExpr') continue;
    const ref = bare(kids(member)[0]), decl = ref?.referencedDecl;
    if (ref?.kind !== 'DeclRefExpr' || !['VarDecl', 'ParmVarDecl'].includes(decl?.kind) || decl.id === set || declared.has(decl.name)) continue;
    // its name as written in the file, or handed to a macro there
    if (ref.place?.file !== file && ref.argument?.file !== file) continue;
    const kind = globals.has(decl.id) ? 'global' : params.has(decl.id) ? 'param' : 'local';
    const named = kind === 'global' ? map.globals?.get(decl.name)
      : kind === 'param' ? info.params.find(p => p.name === decl.name)?.fields
      : info.registers.filter(r => r.name === decl.name).length === 1 ? info.registers.find(r => r.name === decl.name).fields : null;
    const fields = named?.arrow === !!member.isArrow ? named.fields.filter(f => f.name === member.name) : [];
    const field = fields.length === 1 ? fields[0] : null;
    if (!field || field.bits !== undefined || field.offset === null || field.signed === null || field.bytes !== load.bytes || (load.bytes < 4 && field.signed !== load.signed)) continue;
    // the load's address is the field's, by the register it read through
    let at = false;
    if (value.symbol !== undefined) at = kind === 'global' && !named.arrow && value.symbol === decl.name && value.add + load.offset === field.offset;
    else if (value.param !== undefined) at = !value.shl && kind === 'param' && named.arrow && value.param === decl.name && (value.add ?? 0) + load.offset === field.offset && !changes(decl.id);
    else if (named.arrow && load.offset === field.offset) {
      const writers = load.base.writers;
      const loaded = kind === 'global' && load.base.loaded?.symbol === decl.name && load.base.loaded.add === 0 && writers.length === 1 && same(writers[0].file) && writers[0].line >= from && writers[0].line <= to;
      const holds = kind !== 'global' && (held.get(load.base.reg) ?? []).filter(l => l.id === decl.id && begin >= l.scope.begin && end <= l.scope.end
        && writers.every(w => !w.entry && same(w.file) && l.lines.some(r => w.line >= r.from && w.line <= r.to))).length === 1;
      at = loaded || holds;
    }
    if (at) reads.push({ member, name: decl.name, same: `${decl.id} ${member.isArrow ? '->' : '.'}${member.name}`, always: !sometimes.has(node) });
  }
  // reads of one field through one name are one read, as nothing in the statement writes memory between them, and one
  // of them runs each time the statement does, so the copy's read after it is no read the C doesn't make
  if (!reads.length || reads.some(read => read.same !== reads[0].same) || !reads.some(read => read.always)) return null;
  const { member, name } = reads[0];
  const code = `(${name})${member.isArrow ? '->' : '.'}${member.name}`;
  return { at: end, code, pointer: isPointer(member), key: `${end} ${code}` };
}

/**
 * `text`, a game's C file at `file`, with the console's stack: for each function `map` has and `matched` holds, its
 * start and return, its calls' return addresses and registers, and its stack locals at the console's addresses.
 * `addressOf(name)` is where the original has a function, odd in Thumb code, or null. `keeps` is the registers of r1 to r3
 * each function of a shared library leaves as they were, by its name, and at a call of one that leaves r2, as a stub
 * of the BIOS's does, r2 is said, for the BIOS to push. Gives { text, gaps }.
 */
export function withStack({ file, text, tree, map, matched, addressOf, starts = new Set(), without = new Set(), routines = null, valueOf = () => null, keeps = new Map() }) {
  placed(tree);
  // a use of a function-like macro ends at its closing bracket, where clang names only the macro
  for (const node of everything(tree)) {
    const w = node.written;
    if (!w?.endsInMacro || w.file !== file) continue;
    let at = w.end;
    while (/\s/.test(text[at] ?? '')) at++;
    if (text[at] !== '(') continue;
    for (let depth = 0; at < text.length; at++) {
      if (text[at] === '(') depth++;
      else if (text[at] === ')' && --depth === 0) break;
    }
    w.end = at + 1;
    w.closed = true;
  }
  const edits = [], gaps = [], header = ['#include "stack.h"'];
  // the line an offset in the text is on, and the offset each line starts at
  let lineStarts = null;
  const lines = {
    start: line => (lineStarts ??= [0, ...[...text.matchAll(/\n/g)].map(m => m.index + 1)])[line - 1] ?? text.length,
    at: offset => {
      lineStarts ??= [0, ...[...text.matchAll(/\n/g)].map(m => m.index + 1)];
      let low = 0, high = lineStarts.length - 1;
      while (low < high) {
        const mid = (low + high + 1) >> 1;
        if (lineStarts[mid] <= offset) low = mid;
        else high = mid - 1;
      }
      return low + 1;
    },
  };
  // whether a global VarDecl's own value cannot change at runtime, so a direct byte/halfword read matches the original
  const isConstData = decl => {
    const t = decl?.type?.desugaredQualType ?? decl?.type?.qualType ?? '';
    if (!t || /\bvolatile\b/.test(t)) return false;
    if (t.includes('*')) return /\*\s*const\b[^*]*$/.test(t);
    return /\bconst\b/.test(t);
  };
  const constGlobals = new Set();
  {
    const globalsByName = new Map();
    for (const decl of kids(tree)) {
      if (decl.kind !== 'VarDecl' || !decl.name) continue;
      if (!globalsByName.has(decl.name)) globalsByName.set(decl.name, []);
      globalsByName.get(decl.name).push(decl);
    }
    for (const [name, decls] of globalsByName) {
      if (decls.every(isConstData)) constGlobals.add(name);
    }
  }
  const constReadCode = (v, shadowed) => {
    if (without.has('reads') || !v.read || (v.bytes !== 1 && v.bytes !== 2) || !constGlobals.has(v.read.symbol) || shadowed.has(v.read.symbol)) return null;
    const byte = offset => `((uint32_t)((const uint8_t *)&${v.read.symbol})[${v.read.add + offset}])`;
    if (v.bytes === 1) return v.signed ? `((uint32_t)(int32_t)(int8_t)${byte(0)})` : byte(0);
    const u = `(${byte(0)} | (${byte(1)} << 8))`;
    return v.signed ? `((uint32_t)(int32_t)(int16_t)${u})` : u;
  };
  const canValue = (v, shadowed = new Set()) => {
    if (!v || 'unknown' in v) return false;
    if (v.param !== undefined && v.shl) return !without.has('shifts');
    if (v.const !== undefined || v.symbol !== undefined || v.param !== undefined || v.sp !== undefined) return true;
    if (v.read !== undefined) return !without.has('reads') && (v.bytes === 1 || v.bytes === 2) && constGlobals.has(v.read.symbol) && !shadowed.has(v.read.symbol);
    if (v.shift !== undefined) return !without.has('reads') && canValue(v.value, shadowed) && canValue(v.by, shadowed);
    return false;
  };
  // a pointer of the C's goes on the stack as the console's address of what it points to
  const pointer = code => (without.has('pointers') ? code : `gba_stack_address(${code})`);
  const value = (v, where, pointers = new Set(), shadowed = new Set()) => {
    if (v.const !== undefined) return hex(v.const);
    if (v.symbol !== undefined) {
      const add = v.add ? ` + ${hex(v.add)}` : '';
      const code = addressOf(v.symbol);
      return code !== null ? `(${hex(code)}${add})` : pointer(`((uint32_t)(uintptr_t)&${v.symbol}${add})`);
    }
    if (v.param !== undefined) {
      const whole = pointers.has(v.param) ? pointer(`((uint32_t)(uintptr_t)(${v.param}))`) : `((uint32_t)(uintptr_t)(${v.param}))`;
      if (v.shl) {
        if (without.has('shifts')) {
          gaps.push(`${where}: ${v.param}, shifted left by ${v.shl}`);
          return null;
        }
        return `(${whole} << ${v.shl})`;
      }
      return v.add ? `(${whole} + ${hex(v.add)})` : whole;
    }
    if (v.sp !== undefined) return `(gba_stack_sp() + ${hex(v.sp)})`;
    if (v.read !== undefined) {
      const code = constReadCode(v, shadowed);
      if (code !== null) return code;
      gaps.push(`${where}: a load from memory`);
      return null;
    }
    if (v.shift !== undefined) {
      if (!canValue(v, shadowed)) {
        gaps.push(`${where}: a load from memory`);
        return null;
      }
      const val = value(v.value, where, pointers, shadowed);
      const by = value(v.by, where, pointers, shadowed);
      if (v.shift === 'lsl') return `(((${by}) & 0xFFu) >= 32u ? 0u : ((uint32_t)(${val}) << ((${by}) & 0xFFu)))`;
      if (v.shift === 'lsr') return `(((${by}) & 0xFFu) >= 32u ? 0u : ((uint32_t)(${val}) >> ((${by}) & 0xFFu)))`;
      return `((uint32_t)((int32_t)(${val}) >> (((${by}) & 0xFFu) >= 31u ? 31u : ((${by}) & 0xFFu))))`;
    }
    gaps.push(`${where}: ${v.unknown ?? 'a value the C doesn\'t give'}`);
    return null;
  };
  for (const fn of kids(tree).filter(node => node.kind === 'FunctionDecl' && node.place?.file === file)) {
    const body = kids(fn).find(node => node.kind === 'CompoundStmt');
    const info = map.functions[fn.name];
    // a routine the original has in assembly, which no compiler gives back from C: its frame is its table's, also
    // when its twin's assembly for the console's build is proven by the same bytes, as the C a Dreamport runs is still
    // what the stack's points are written in, and the console's compiler gives no frame for a routine written as
    // assembly (#1726)
    const routine = routines?.[fn.name];
    if (body?.place && routine && !without.has('routines') && addressOf(fn.name) !== null) {
      const made = routineFrame({ fn, body, text, file, tree, routine, address: addressOf(fn.name), addressOf, valueOf });
      header.push(...made.header);
      edits.push(...made.edits);
      gaps.push(...made.gaps);
      continue;
    }
    if (!body?.place || !info) continue;
    const address = addressOf(fn.name);
    if (address === null) continue;
    // its start: the pushes and the frame, and a variable whose end is the function's return. One not proven by the
    // same bytes takes its frame's room, as the console's compiler lays out its C, so the frames below it are in
    // their places, and nothing more: its pushes are gaps, and its calls say nothing
    const proven = matched.has(fn.name), started = !proven && starts.has(fn.name) && !without.has('starts');
    const pushes = info.pushes.map(p => `{ ${REGISTER[p.reg]}, ${p.slot} }`).join(', ');
    header.push(`static const gba_push gba_pushes_${fn.name}[] = { ${pushes || '{ 0, 0 }'} };`);
    header.push(`static const gba_frame gba_frame_${fn.name} = { ${info.pushes.length}, gba_pushes_${fn.name}, ${info.frame}, ${proven ? 'GBA_STACK_PROVEN' : started ? 'GBA_STACK_START_PROVEN' : 'GBA_STACK_UNPROVEN'} };`);
    const enterEdit = { at: body.place.begin + 1, cut: 0, put: ` uint32_t gba_stack_in_ __attribute__((cleanup(gba_stack_leave))) = gba_stack_enter(&gba_frame_${fn.name});` };
    edits.push(enterEdit);
    if (started) {
      gaps.push(`${fn.name}: proven only at its start, so its ${info.pushes.length} pushes are kept, and its own registers, its locals and where its calls go back to are left out`);
      continue;
    }
    if (!proven) {
      gaps.push(`${fn.name}: not proven by the same bytes, so its frame takes its room and its ${info.pushes.length} pushes and its locals are left out`);
      continue;
    }
    const pointers = new Set(kids(fn).filter(node => node.kind === 'ParmVarDecl' && isPointer(node)).map(node => node.name));
    const shadowed = new Set([...everything(fn)].filter(node => node.kind === 'ParmVarDecl' || node.kind === 'VarDecl').map(node => node.name));
    // Unconditional straight-line compiler spill stores into non-local frame slots run right after entering the frame.
    const overlaps = (a, ab, b, bb) => a < b + bb && b < a + ab;
    const entryStores = new Set();
    if (!without.has('spills') && info.frame > 0) {
      const stores = info.stores ?? [];
      for (const store of stores) {
        if (!store.entry || store.fbreg === null || store.fbreg < 0 || store.fbreg + store.bytes > info.frame) continue;
        if ((info.locals ?? []).some(l => l.bytes && overlaps(store.fbreg, store.bytes, l.fbreg, l.bytes))) continue;
        if (stores.some(other => other !== store && other.fbreg !== null && overlaps(store.fbreg, store.bytes, other.fbreg, other.bytes))) continue;
        if (!canValue(store.value, shadowed)) continue;
        const c = value(store.value, `${fn.name} entry, its store at frame ${store.fbreg}`, pointers, shadowed);
        if (c !== null) {
          entryStores.add(store);
          enterEdit.put += ` gba_stack_store(${store.fbreg}, ${c}, ${store.bytes});`;
        }
      }
    }
    const held = without.has('locals') ? new Map() : heldLocals(body, info, text, file, without.has('params') ? null : fn);
    // a field the C reads into a register, read again into a variable of the copy's own right after its statement, for
    // each call it's kept across (#2218): each variable by the statement and the read, declared where the body starts
    let bases = null;
    const reread = new Map();
    const fieldOf = load => {
      if (without.has('fields') || !load) return null;
      bases ??= heldLocals(body, info, text, file, fn);
      const read = fieldRead({ load, fn, body, info, map, tree, text, file, held: bases, lines });
      if (!read) return null;
      if (!reread.has(read.key)) {
        const name = `gba_read_${reread.size}`;
        reread.set(read.key, name);
        edits.push({ at: body.place.begin + 1, cut: 0, put: ` uint32_t ${name} = 0;` });
        edits.push({ at: read.at, cut: 0, put: ` ${name} = (uint32_t)(uintptr_t)(${read.code});` });
      }
      return read.pointer ? pointer(reread.get(read.key)) : reread.get(read.key);
    };
    // a register the paths to a call disagree about, each having left a number in it on a line of its own: a variable
    // of the copy's own takes each number just before that line's statement, so at the call it holds the number of
    // the line that ran last, as the register does. Only where each line starts with one statement of a block the
    // file writes, in no loop, and nothing in the function jumps to a label.
    const paths = new Map();
    const loopKinds = new Set(['ForStmt', 'WhileStmt', 'DoStmt']);
    let statements = null;
    const pathOf = sets => {
      if (without.has('paths') || !sets) return null;
      if (!statements) {
        statements = [];
        let jumps = false;
        const walk = (node, looped) => {
          if (node.kind === 'LabelStmt' || node.kind === 'GotoStmt' || node.kind === 'IndirectGotoStmt') jumps = true;
          if (node.kind === 'CompoundStmt' && node.place?.file === file) {
            for (const stmt of kids(node)) if (stmt.written?.file === file) statements.push({ begin: stmt.written.begin, line: lines.at(stmt.written.begin), looped });
          }
          // a macro's own loop, as `do { } while (0)` is, is one statement where the file uses the macro
          const loop = loopKinds.has(node.kind) && !!node.place;
          for (const inner of kids(node)) walk(inner, looped || loop);
        };
        walk(body, false);
        if (jumps) statements = [];
      }
      const key = JSON.stringify(sets);
      if (paths.has(key)) return paths.get(key);
      const at = [];
      for (const set of sets) {
        const here = statements.filter(stmt => stmt.line === set.line);
        const mine = !set.file || set.file.split('/').pop() === file.split('/').pop();
        if (!mine || here.length !== 1 || here[0].looped || text.slice(lines.start(set.line), here[0].begin).trim() !== '') {
          paths.set(key, null);
          return null;
        }
        at.push({ at: lines.start(set.line), value: hex(set.value.const) });
      }
      const name = `gba_path_${[...paths.values()].filter(Boolean).length}`;
      edits.push({ at: body.place.begin + 1, cut: 0, put: ` uint32_t ${name} = 0;` });
      for (const set of at) edits.push({ at: set.at, cut: 0, put: `${name} = ${set.value}; ` });
      paths.set(key, name);
      return name;
    };
    // What a call's argument in register `a` holds, as the C has it by then, for a register the code copied there: a
    // local or a parameter given as it is, a word, a pointer or an unsigned number of one or two bytes, which the
    // console's compiler holds widened with zeros. Not one the call makes another type of, whose register may hold it
    // before or after that, and only where each argument before it takes one register (#2734).
    const handedOf = (call, a) => {
      if (a === undefined || without.has('handed')) return null;
      const args = kids(call).slice(1), typeOf = node => (node?.type?.desugaredQualType ?? node?.type?.qualType ?? '').replace(/\b(const|volatile)\b/g, '').replace(/\s+/g, ' ').trim();
      const isPointer = type => /\*$/.test(type), words = /^(unsigned |signed )?(int|long|char|short|_Bool)$/;
      if (a >= args.length || args.slice(0, a + 1).some(arg => !isPointer(typeOf(arg)) && !words.test(typeOf(arg)))) return null;
      // a struct given back through memory takes the first register for where it goes
      const back = typeOf(call);
      if (back !== 'void' && !isPointer(back) && !words.test(back)) return null;
      let own = args[a];
      while (['ImplicitCastExpr', 'CStyleCastExpr', 'ParenExpr'].includes(own?.kind)) own = kids(own)[0];
      if (own?.kind !== 'DeclRefExpr' || !['VarDecl', 'ParmVarDecl'].includes(own.referencedDecl?.kind)) return null;
      const type = typeOf(args[a]), was = typeOf(own);
      if (isPointer(type) && isPointer(was)) return pointer(`((uint32_t)(uintptr_t)(gba_arg${a}_))`);
      return type === was && /^(unsigned (int|long|char|short)|int|long)$/.test(type) ? `((uint32_t)(gba_arg${a}_))` : null;
    };
    // the calls through a pointer, each by its line, to tell one from another
    const through = [...everything(body)].filter(node => node.kind === 'CallExpr' && calleeName(node) === null);
    // its stack locals, kept where the console keeps them, with every use of each there, but for one the console's
    // compiler stores there only on some of the lines that set it, which stays the C's own and is written to the
    // console's stack on those lines alone (#2224)
    const moved = new Map(), partly = new Map();
    for (const decl of everything(body)) {
      if (decl.kind !== 'VarDecl' || !decl.name_at || decl.name_at.file !== file) continue;
      const local = info.locals.find(l => l.name === decl.name);
      if (!local) continue;
      // every use of it has to be in the file's own text, not a macro's, to be moved with it
      const uses = [...everything(body)].filter(ref => ref.kind === 'DeclRefExpr' && ref.referencedDecl?.id === decl.id);
      if (uses.some(ref => !ref.place || ref.place.file !== file)) {
        gaps.push(`${fn.name}: its local ${decl.name} is used in a macro, so it stays off the console's stack`);
        continue;
      }
      const some = without.has('stores') ? null : partlyStored(decl, local, body, info, text, file);
      if (some) {
        partly.set(decl.id, some);
        for (const set of some.sets) {
          edits.push({ at: set.place.begin, cut: 0, put: `(*gba_at_${decl.name} = (`, edge: true });
          edits.push({ at: set.place.end, cut: 0, put: '))', edge: true });
        }
        continue;
      }
      moved.set(decl.id, decl.name);
      edits.push({ at: decl.name_at.offset, cut: decl.name.length, put: `gba_own_${decl.name}` });
    }
    for (const stmt of everything(body)) {
      if (stmt.kind !== 'DeclStmt' || !stmt.place) continue;
      for (const decl of kids(stmt).filter(d => moved.has(d.id) || partly.has(d.id))) {
        const local = info.locals.find(l => l.name === decl.name), own = partly.has(decl.id) ? decl.name : `gba_own_${decl.name}`;
        const init = !kids(decl).length ? '' : partly.has(decl.id) ? (partly.get(decl.id).init ? ` *gba_at_${decl.name} = ${own};` : '') : ` __builtin_memcpy(gba_at_${decl.name}, &${own}, sizeof ${own});`;
        // the same size as the console's compiler gives it, or the build stops here
        const size = local.bytes ? ` _Static_assert(sizeof ${own} == ${local.bytes}, "${decl.name} isn't the size the console's compiler gives it");` : '';
        edits.push({ at: stmt.place.end, cut: 0, put: `${size} __typeof__(${own}) *const gba_at_${decl.name} = gba_stack_local(${local.fbreg});${init}` });
      }
    }
    for (const ref of everything(body)) {
      if (ref.kind === 'DeclRefExpr' && moved.has(ref.referencedDecl?.id) && ref.place) edits.push({ at: ref.place.begin, cut: ref.place.end - ref.place.begin, put: `(*gba_at_${moved.get(ref.referencedDecl.id)})` });
    }
    // its calls: each found among the original's by its line and the function it calls
    for (const call of everything(body)) {
      if (call.kind !== 'CallExpr') continue;
      // a call that starts with a macro's use, as one through a pointer a macro names, is where that use is written
      if (!call.place && call.written && call.written.file === file && !call.written.endsInMacro) call.place = { file, begin: call.written.begin, end: call.written.end };
      if (!call.place) continue;
      const name = calleeName(call), line = lineOf(text, call.place.begin);
      // one through a pointer is the original's `bl _call_via_rN` on its line
      const pointed = name === null;
      if (pointed && without.has('through')) continue;
      const sites = info.calls.filter(c => c.callee === name && c.line === line);
      if (!pointed && !info.calls.some(c => c.callee === name)) continue;
      const called = pointed ? 'a function through a pointer' : name;
      // a call whose arguments a macro wrote has no place in the file to take them from
      if (kids(call).some(part => !part.written || part.written.file !== file)) {
        gaps.push(`${fn.name} line ${line}: its call of ${called} is written by a macro`);
        continue;
      }
      if (sites.length !== 1 || (pointed && through.filter(other => other.place && lineOf(text, other.place.begin) === line).length !== 1)) {
        gaps.push(`${fn.name} line ${line}: ${sites.length ? 'more than one call of' : 'no call found of'} ${called}`);
        continue;
      }
      const site = sites[0], hooks = [`gba_stack_call(${hex((address & ~1) + site.returnOffset + 1)});`];
      for (const [reg, v] of Object.entries(site.regs ?? {})) {
        // a register the arithmetic can't follow may still be a local's own
        const writers = site.writers?.[reg] ?? [{ entry: true }];
        const known = canValue(v, shadowed);
        const local = !known && v.caller === undefined
          ? (held.get(reg) ?? []).filter(l => call.place.begin >= l.scope.begin && call.place.end <= l.scope.end && l.lines.every(r => line < r.from || line > r.to)
            && l.uses.some(at => at >= call.place.begin) && writers.every(w => !w.entry && l.lines.some(r => w.line >= r.from && w.line <= r.to) && (!w.file || w.file.split('/').pop() === file.split('/').pop())))
          : [];
        // a register that holds another of the caller's as the function started, as a high one is saved through a
        // low one, holds what the kit kept of that one then, or nothing known where it kept nothing (#2120)
        if (v.caller !== undefined && REGISTER[v.caller] !== undefined && !without.has('callers')) {
          hooks.push(`gba_stack_set(${REGISTER[reg]}, gba_stack_asm_caller(${REGISTER[v.caller]}));`);
          continue;
        }
        // or, loaded from memory, a field the C reads in the statement that load is in (#2218)
        const field = local.length !== 1 && !known && v.caller === undefined ? fieldOf(site.loads?.[reg]) : null;
        // with the number added to it since, where one was (#2445)
        const read = field && site.loads[reg].plus ? `((uint32_t)(${field}) + 0x${(site.loads[reg].plus >>> 0).toString(16).toUpperCase()}u)` : field;
        const path = local.length !== 1 && !read && !known && v.caller === undefined ? pathOf(site.sets?.[reg]) : null;
        // or what the call is given in the register it was copied into (#2734)
        const given = local.length !== 1 && !read && !path && !known && v.caller === undefined ? handedOf(call, site.handed?.[reg]) : null;
        const c = local.length === 1
          ? (local[0].pointer ? pointer(`((uint32_t)(uintptr_t)(${local[0].name}))`) : `((uint32_t)(${local[0].name}))`)
          : read ?? path ?? given ?? value(v, `${fn.name} line ${line}, ${reg} at its call of ${called}`, pointers, shadowed);
        hooks.push(c === null ? `gba_stack_unknown(${REGISTER[reg]});` : `gba_stack_reg(${REGISTER[reg]}, ${c});`);
      }
      // r2 as the call leaves it to a function that hands it on as it is, as a BIOS stub does to its swi (#2120)
      if (!pointed && keeps.get(name)?.includes(2) && !without.has('bios r2')) {
        const c = site.args?.r2 && canValue(site.args.r2, shadowed) ? value(site.args.r2, `${fn.name} line ${line}, r2 at its call of ${called}`, pointers, shadowed) : null;
        if (c !== null) hooks.push(`gba_stack_reg(2, ${c});`);
      }
      for (const store of (info.stores ?? []).filter(s => s.line === line && !entryStores.has(s))) {
        const c = value(store.value, `${fn.name} line ${line}, its store at frame ${store.fbreg}`, pointers, shadowed);
        if (c !== null) hooks.push(`gba_stack_store(${store.fbreg}, ${c}, ${store.bytes});`);
      }
      edits.push({ call, hooks: hooks.join(' ') });
    }
  }
  return { text: render(text, edits), header: header.join('\n'), gaps };
}

// --- a routine the original has in assembly

// a callee's text, with no spaces, as a table's notes name it
const tidy = written => written.replace(/\s+/g, '');
const NO_VALUE = 0xFF, NO_SP = 'GBA_STACK_NO_SP';

// the arguments of a macro's use that starts at `open`, its opening bracket in `text`: { args, end }, end after the ')'
function macroArguments(text, open) {
  const args = [];
  let depth = 0, from = open + 1;
  for (let at = open; at < text.length; at++) {
    const c = text[at];
    if (c === '(' || c === '[' || c === '{') depth++;
    else if (c === ')' || c === ']' || c === '}') {
      if (--depth === 0) {
        args.push(text.slice(from, at).trim());
        return { args, end: at + 1 };
      }
    } else if (c === ',' && depth === 1) {
      args.push(text.slice(from, at).trim());
      from = at + 1;
    }
  }
  return null;
}

// The ways from one point of a routine to another, as one step of its frame: where its execution can go from `leave`
// (the instructions after the last anchor) to `target`, not through another of its anchors, calls or exits. Gives null
// when there's no way, or the instructions every way passes, in their order, and those only some ways do.
function ways(routine, leave, target, stops) {
  const instrs = routine.instrs;
  // from `from`, within `within`, never through `without`: whether a way reaches the target, or comes back to `back`
  const walk = (from, within, { without = -1, back = -1 } = {}) => {
    const seen = new Set(), queue = from.filter(i => i !== without && within(i));
    while (queue.length) {
      const i = queue.shift();
      if (i === back) return true;
      if (seen.has(i)) continue;
      seen.add(i);
      if (i === target) {
        if (back < 0) return true;
        continue;
      }
      if (stops.has(i)) continue;
      queue.push(...instrs[i].next.filter(j => j !== without && within(j)));
    }
    return false;
  };
  // what a way from `leave` reaches, and of that, what reaches the target
  const reached = new Set(), queue = [...leave];
  while (queue.length) {
    const i = queue.shift();
    if (reached.has(i)) continue;
    reached.add(i);
    if (i !== target && !stops.has(i)) queue.push(...instrs[i].next);
  }
  if (!reached.has(target)) return null;
  const on = new Set([target]);
  for (let grew = true; grew;) {
    grew = false;
    for (const i of reached) if (!on.has(i) && !stops.has(i) && instrs[i].next.some(j => on.has(j))) { on.add(i); grew = true; }
  }
  const within = i => on.has(i);
  // an instruction every way passes is one without which the target can't be reached
  const every = [...on].filter(i => i !== target && !walk(leave, within, { without: i }));
  const some = [...on].filter(i => i !== target && !every.includes(i));
  // those every way passes, in the order a way passes them
  const order = [];
  const seen = new Set();
  for (let at = leave.find(within); at !== undefined && at !== target && !seen.has(at); at = instrs[at].next.find(j => within(j) && walk([j], within))) {
    seen.add(at);
    if (every.includes(at)) order.push(at);
  }
  // whether an instruction can run again before the target
  const again = i => walk(instrs[i].next, within, { back: i });
  return { every: order.length === every.length ? order : every.sort((a, b) => a - b), some, again };
}

/**
 * A twin of a routine its game's original has in assembly, with the routine's frame from a library's table
 * (stack-map.mjs, routineMap): its pushes and its stores to the stack written where its C reaches the points the table
 * pairs with the routine's (its calls, its returns and the runs it times), each with what the Dreamport holds as it
 * runs, and its calls made from where the routine makes them. Gives { header, edits, gaps }.
 */
function routineFrame({ fn, body, text, file, tree, routine, address, addressOf, valueOf }) {
  const name = fn.name, header = [], edits = [], gaps = [];
  const instrs = routine.instrs;
  const all = [...everything(body)];
  const params = kids(fn).filter(node => node.kind === 'ParmVarDecl');
  const hexOf = n => `0x${(n >>> 0).toString(16).toUpperCase()}u`;
  // the C of a value, or null for one nothing the Dreamport holds gives
  const cOf = v => {
    if (v.const !== undefined) return `(uint64_t)${hexOf(v.const)}`;
    if (v.symbol !== undefined) {
      const at = addressOf(v.symbol) ?? valueOf(v.symbol);
      return at === null ? null : `(uint64_t)${hexOf(at + (v.add ?? 0))}`;
    }
    if (v.param !== undefined) return params.some(p => p.name === v.param) && !v.shl ? `gba_arg_${v.param}_` : null;
    if (v.sp !== undefined) return `gba_stack_asm_sp(${v.sp})`;
    if (v.caller !== undefined) return `gba_stack_asm_caller(${v.caller === 'lr' ? 14 : Number(v.caller.slice(1))})`;
    if (v.load !== undefined) return `gba_stack_peek(${hexOf(v.load)}, ${v.bytes})`;
    if (v.c !== undefined) return v.pointer ? `(uint64_t)gba_stack_address((uint32_t)(uintptr_t)(${v.c}))` : `(uint64_t)(uint32_t)(uintptr_t)(${v.c})`;
    return null;
  };
  const why = v => v.unknown ?? (v.symbol !== undefined ? `the address of ${v.symbol}, which the version doesn't give` : v.param !== undefined ? `${v.param}, which isn't a parameter of the twin` : 'a value nothing gives');

  // the twin's points: its start, its calls, its returns, its end, and the runs it times of this routine
  const anchors = [{ kind: 'entry', arrive: null, leave: [0], sp: null }];
  const asmAnchors = instrs.map((ins, i) => (ins.anchor ? { ...ins.anchor, i } : null)).filter(Boolean);
  const callsInC = [];
  for (const call of all) {
    if (call.kind !== 'CallExpr') continue;
    if (!call.place && call.written && call.written.file === file && !call.written.endsInMacro) call.place = { file, begin: call.written.begin, end: call.written.end };
    if (!call.place) continue;
    const callee = kids(call)[0];
    if (!callee?.written || callee.written.file !== file) continue;
    callsInC.push({ call, text: tidy(text.slice(callee.written.begin, callee.written.end)) });
  }
  callsInC.sort((a, b) => a.call.place.begin - b.call.place.begin);
  const counted = new Map();
  for (const c of callsInC) {
    counted.set(c.text, (counted.get(c.text) ?? 0) + 1);
    c.n = counted.get(c.text);
    const asm = asmAnchors.find(a => (a.kind === 'call' || a.kind === 'jump') && tidy(a.text) === c.text && (a.n === null || a.n === c.n));
    if (!asm) {
      edits.push({ call: c.call, hooks: 'gba_stack_asm_unpaired();' });
      gaps.push(`${name} line ${lineOf(text, c.call.place.begin)}: its call of ${c.text} is none the routine's table pairs with one of its own`);
      continue;
    }
    asm.paired = true;
    const ins = instrs[asm.i];
    anchors.push({ kind: asm.kind, arrive: asm.i, leave: asm.kind === 'call' ? ins.next : [], sp: ins.sp, regs: ins.regs, call: c.call, at: asm.i });
  }
  const returns = all.filter(node => node.kind === 'ReturnStmt' && node.written?.file === file).sort((a, b) => a.written.begin - b.written.begin);
  returns.forEach((ret, k) => {
    const asm = asmAnchors.find(a => a.kind === 'return' && (a.n === null || a.n === k + 1));
    if (asm) asm.paired = true;
    anchors.push({ kind: 'return', arrive: asm ? asm.i : null, leave: [], sp: null, ret });
  });
  {
    const asm = asmAnchors.find(a => a.kind === 'end') ?? asmAnchors.find(a => a.kind === 'return' && a.n === null);
    if (asm) asm.paired = true;
    anchors.push({ kind: 'end', arrive: asm ? asm.i : null, leave: [], sp: null });
  }
  // the runs it times, by the routine's name or another it has, each a statement of its own
  const names = new Set([name, ...(routine.aliases ?? [])]);
  const bodyText = text.slice(body.place.begin, body.place.end).replace(/\/\*[\s\S]*?\*\/|\/\/.*$/gm, gone => ' '.repeat(gone.length));
  for (const m of bodyText.matchAll(/\bM4A_TIME(_WHEN)?\s*\(/g)) {
    const begin = body.place.begin + m.index, use = macroArguments(text, begin + m[0].length - 1);
    if (!use) continue;
    const [when, ...rest] = m[1] ? use.args : [null, ...use.args];
    const [own, from, to] = rest;
    if (!names.has(own)) continue;
    let end = use.end;
    while (/\s/.test(text[end] ?? '')) end++;
    if (text[end] !== ';') continue;
    const first = instrs.findIndex(ins => ins.offset === Number(from));
    const last = instrs.findIndex(ins => ins.offset <= Number(to) && Number(to) < ins.offset + ins.bytes);
    const straight = first >= 0 && last >= first && instrs.slice(first, last).every((ins, k) => ins.next.includes(first + k + 1));
    if (!straight) {
      gaps.push(`${name} line ${lineOf(text, begin)}: its timed run ${from} to ${to} isn't one of the routine's straight runs`);
      continue;
    }
    anchors.push({ kind: 'run', from: first, arrive: last, leave: instrs[last].next, sp: null, begin, end: end + 1, when });
  }
  for (const a of asmAnchors.filter(a => !a.paired)) gaps.push(`${name}: the table pairs its instruction at offset 0x${instrs[a.i].offset.toString(16)} with ${a.kind === 'call' || a.kind === 'jump' ? `a ${a.kind} of ${a.text}` : `a ${a.kind}`} its twin doesn't have`);

  // the steps from each anchor to each other one, with the stores on the way
  const stops = new Set(instrs.map((ins, i) => (ins.call || ins.anchor || !ins.next.length ? i : -1)).filter(i => i >= 0));
  const steps = [], writes = [], valuesOf = anchors.map(() => []);
  const covered = new Set();
  const valueIndex = (b, c) => {
    if (c === null) return NO_VALUE;
    let k = valuesOf[b].indexOf(c);
    if (k < 0) {
      k = valuesOf[b].length;
      valuesOf[b].push(c);
    }
    return k;
  };
  const unknownWhy = new Set();
  anchors.forEach((B, b) => {
    if (B.arrive === null) return;
    anchors.forEach((A, a) => {
      let list;
      // a run that ends with the call, jump or exit the next point is: nothing more on the way
      if (A.kind === 'run' && B.kind !== 'run' && A.arrive === B.arrive) list = [];
      else {
        const target = B.kind === 'run' ? B.from : B.arrive;
        const found = ways(routine, A.leave, target, stops);
        if (!found) return;
        list = [];
        for (const i of found.every) for (const w of instrs[i].writes) {
          const c = found.again(i) && w.value.c !== undefined ? null : cOf(w.value);
          if (c === null) unknownWhy.add(`its store at offset 0x${instrs[i].offset.toString(16)}: ${found.again(i) && w.value.c !== undefined ? 'one in a loop, whose last value its C doesn\'t keep' : why(w.value)}`);
          list.push({ slot: w.slot, bytes: w.bytes, c });
          covered.add(i);
        }
        for (const i of found.some) for (const w of instrs[i].writes) {
          // one the table says holds what a store every way makes there holds, as the C has it then, changes nothing
          if (w.value.c !== undefined && list.some(each => each.slot === w.slot && each.bytes === w.bytes && each.c === cOf(w.value))) continue;
          unknownWhy.add(`its store at offset 0x${instrs[i].offset.toString(16)}, on only some of the ways between two of its points`);
          list.push({ slot: w.slot, bytes: w.bytes, c: null });
        }
        if (B.kind === 'run') for (let i = B.from; i <= B.arrive; i++) for (const w of instrs[i].writes) {
          const c = cOf(w.value);
          if (c === null) unknownWhy.add(`its store at offset 0x${instrs[i].offset.toString(16)}: ${why(w.value)}`);
          list.push({ slot: w.slot, bytes: w.bytes, c });
          covered.add(i);
        }
      }
      if (list.some(w => w.slot === null)) unknownWhy.add('a store to the stack at a place it can\'t follow');
      steps.push({ from: a, to: b, first: writes.length, count: list.length });
      for (const w of list) writes.push({ slot: w.slot ?? 0, bytes: w.slot === null ? 0 : w.bytes, value: valueIndex(b, w.c) });
    });
  });
  for (const why_ of unknownWhy) gaps.push(`${name}: ${why_}`);
  instrs.forEach((ins, i) => { if (ins.writes.length && !covered.has(i) && ins.op !== 'arm') gaps.push(`${name}: its store at offset 0x${ins.offset.toString(16)} is on no way between two points its twin reaches`); });
  if (instrs.some(ins => ins.op === 'arm')) gaps.push(`${name}: its ARM code, which the tools' assembler doesn't read, so what it stores is left out`);

  const id = `gba_asm_${name}`;
  header.push(`static const gba_asm_write ${id}_writes[] = { ${writes.map(w => `{ ${w.slot}, ${w.bytes}, ${w.value} }`).join(', ') || '{ 0, 0, 0xFF }'} };`);
  header.push(`static const gba_asm_step ${id}_steps[] = { ${steps.map(s => `{ ${s.from}, ${s.to}, ${s.first}, ${s.count} }`).join(', ') || '{ 0xFF, 0xFF, 0, 0 }'} };`);
  header.push(`static const int16_t ${id}_sp[] = { ${anchors.map(a => ((a.kind === 'call' || a.kind === 'jump') && a.sp !== null ? a.sp : NO_SP)).join(', ')} };`);
  header.push(`static const gba_asm ${id} = { ${id}_steps, ${steps.length}, ${id}_writes, ${id}_sp };`);
  const values = b => (valuesOf[b].length ? `(const uint64_t[]){ ${valuesOf[b].join(', ')} }` : '0');
  const at = b => `gba_stack_asm_at(${b}, ${values(b)});`;
  // its start, with the parameters the routine's registers hold kept as they arrive
  const kept = Object.values(routine.args ?? {}).map(arg => params.find(p => p.name === arg)).filter(Boolean);
  for (const arg of Object.values(routine.args ?? {})) if (!params.some(p => p.name === arg)) gaps.push(`${name}: the table names ${arg}, which isn't a parameter of its twin`);
  const keep = kept.map(p => ` const uint64_t gba_arg_${p.name}_ __attribute__((unused)) = ${isPointer(p) ? `gba_stack_address((uint32_t)(uintptr_t)(${p.name}))` : `(uint32_t)(uintptr_t)(${p.name})`};`).join('');
  edits.push({ at: body.place.begin + 1, cut: 0, put: ` uint32_t gba_stack_in_ __attribute__((cleanup(gba_stack_leave))) = gba_stack_asm_enter(&${id});${keep}` });
  anchors.forEach((A, b) => {
    if (A.kind === 'call' || A.kind === 'jump') {
      const regs = Object.entries(A.regs ?? {}).map(([reg, v]) => `gba_stack_set(${Number(reg.slice(1))}, ${cOf(v) ?? 'GBA_STACK_NONE'});`).join(' ');
      const ret = A.kind === 'call' ? `gba_stack_call(${hexOf((address & ~1) + instrs[A.at].offset + 4 + 1)});` : 'gba_stack_jump();';
      edits.push({ call: A.call, hooks: `${at(b)} ${ret} ${regs}` });
    } else if (A.kind === 'return') {
      const ret = A.ret, begin = ret.written.begin;
      let semi = ret.written.end;
      while (semi < text.length && text[semi] !== ';') semi++;
      if (kids(ret).length) {
        edits.push({ at: begin, cut: 'return'.length, put: '{ __auto_type gba_returned_ = (' });
        edits.push({ at: semi, cut: 1, put: `); ${at(b)} return gba_returned_; }` });
      } else {
        edits.push({ at: begin, cut: 0, put: `{ ${at(b)} ` });
        edits.push({ at: semi + 1, cut: 0, put: ' }' });
      }
    } else if (A.kind === 'end') {
      edits.push({ at: body.place.end - 1, cut: 0, put: ` ${at(b)} ` });
    } else if (A.kind === 'run') {
      edits.push({ at: A.begin, cut: 0, put: '{ ' });
      edits.push({ at: A.end, cut: 0, put: ` ${A.when ? `if (${A.when}) ` : ''}${at(b)} }` });
    }
  });
  return { header, edits, gaps };
}

// The text with every edit made: a call's edit puts its arguments in variables first, so its hooks run after them and
// just before it, with the calls inside its arguments made the same way.
function render(text, edits) {
  const plain = edits.filter(e => !e.call), calls = edits.filter(e => e.call);
  const within = (from, to) => {
    const inside = [...plain.filter(e => e.at >= from && e.at + e.cut <= to), ...calls.filter(e => e.call.place.begin >= from && e.call.place.end <= to)];
    // only the outermost calls: those inside them are made with them
    const top = inside.filter(e => !e.call || !calls.some(o => o !== e && o.call.place.begin <= e.call.place.begin && o.call.place.end >= e.call.place.end && (o.call.place.begin < e.call.place.begin || o.call.place.end > e.call.place.end)));
    // an edge, text put around an expression, that touches a call's start or end is outside it, as `x = f()` ends where
    // its call does
    const topPlain = top.filter(e => !e.call).filter(e => !calls.some(o => top.includes(o) && o.call.place.begin <= e.at && e.at + e.cut <= o.call.place.end
      && !(e.edge && (e.at === o.call.place.begin || e.at === o.call.place.end))));
    const pieces = [...topPlain.map(e => ({ from: e.at, to: e.at + e.cut, put: e.put })), ...top.filter(e => e.call).map(e => ({ from: e.call.place.begin, to: e.call.place.end, put: callText(e) }))];
    pieces.sort((a, b) => a.from - b.from || a.to - b.to);
    let out = '', at = from;
    for (const piece of pieces) {
      out += text.slice(at, piece.from) + piece.put;
      at = piece.to;
    }
    return out + text.slice(at, to);
  };
  const callText = e => {
    const [callee, ...args] = kids(e.call);
    const names = args.map((_, i) => `gba_arg${i}_`);
    const set = args.map((arg, i) => `__auto_type ${names[i]} = (${within(arg.written.begin, arg.written.end)});`).join(' ');
    return `({ ${set} ${e.hooks} ${within(callee.written.begin, callee.written.end)}(${names.join(', ')}); })`;
  };
  return within(0, text.length);
}

// --- a copy kept from one run to the next

const sha1 = bytes => createHash('sha1').update(bytes).digest('hex');
// the tools a copy is made by: this file, what it reads the two compilers' work with, and what loads clang
const TOOLS = ['stack.mjs', 'stack-map.mjs', 'thumb.mjs', 'match.mjs', '../lib/clang.mjs'].map(name => fileURLToPath(new URL(`./${name}`, import.meta.url)));

// A folder of names and bytes, as the compilers are given them, as a Map of each file's path to its bytes.
function flat(folder, under, into) {
  for (const [name, held] of Object.entries(folder)) {
    if (Buffer.isBuffer(held) || held instanceof Uint8Array) into.set(`${under}${name}`, Buffer.from(held));
    else flat(held, `${under}${name}/`, into);
  }
  return into;
}

/**
 * Every file of `files`, a Map of paths to bytes, that the file at `start` can take in: itself, and each file an
 * #include or an #embed names, or a __has_include asks after, in it or in one of those, sorted. A file is taken by its
 * name alone, wherever it is among them, so it's every file the compiler could find by that name and more, never
 * fewer, and a file asked after that isn't there yet is found once it is. All of them when a macro names one, as then
 * the text doesn't say which.
 */
export function reachedFrom(start, files) {
  const all = () => [...files.keys()].sort(), named = new Map();
  for (const path of files.keys()) {
    const name = path.split('/').pop();
    if (!named.has(name)) named.set(name, []);
    named.get(name).push(path);
  }
  const found = new Set([start]), queue = [start];
  while (queue.length) {
    // with each line that ends in a backslash joined to the next, as the compiler joins them first
    const text = files.get(queue.pop()).toString('latin1').replace(/\\\r?\n/g, '');
    const take = target => {
      for (const path of named.get((target[1] ?? target[2]).split(/[\\/]/).pop()) ?? []) {
        if (found.has(path)) continue;
        found.add(path);
        queue.push(path);
      }
    };
    // read twice: as it is, where only a name written out counts, since a comment may say anything, and with its
    // comments blanked, where a directive that names no file outright is one a macro names
    for (const [code, strict] of [[text, false], [text.replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, ' '), true]]) {
      for (const [, rest] of code.matchAll(/(?:#|%:)[ \t]*(?:include_next|include|import|embed)\b([^\n]*)/g)) {
        const target = /^[ \t]*(?:"([^"\n]+)"|<([^>\n]+)>)/.exec(rest);
        if (target) take(target);
        else if (strict) return all();
      }
      // a file asked after: by its name, as an include's, and one that only asks whether the compiler has the
      // question, as defined(__has_include) does, asks after none
      for (const asked of code.matchAll(/__has_(?:include_next|include|embed)\b/g)) {
        const target = /^\s*\(\s*(?:"([^"\n]+)"|<([^>\n]+)>)/.exec(code.slice(asked.index + asked[0].length));
        if (target) take(target);
        else if (strict && !/(?:defined\s*\(?\s*|(?:#|%:)\s*ifn?def\s+)$/.test(code.slice(Math.max(0, asked.index - 40), asked.index))) return all();
      }
    }
  }
  return [...found].sort();
}

// Everything a file's copy is made from but the answers of addressOf and valueOf, as one hash, or null when it can't
// be said: the tools, the two compilers and what each is asked, the file and every file it can take in, of those
// clang's tree is read from (`filesTree`) and those the console's compiler's preprocessor is given (`root`), and what
// the version's proofs say of the functions the file defines. `seen` keeps what was read for the next file's key.
function copyKey({ file, repo, root, includes, compiler, args, filesTree, clang, defined, matched, same = new Map(), routines = null, routinesFrom, seen = new Map(), keeps = new Map() }) {
  const inRepo = path => relative(repo, path).split('\\').join('/');
  const once = (what, make) => {
    if (!seen.has(what)) seen.set(what, make());
    return seen.get(what);
  };
  const marked = path => once(`mark ${path}`, () => (existsSync(path) ? sha1(readFileSync(path)) : null));
  const tools = TOOLS.map(marked), cc = marked(compilerPath(compiler.name));
  if (!clang || !cc || tools.includes(null) || (routines && routinesFrom === undefined)) return null;
  const tree = once('tree', () => flat(filesTree, '', new Map()));
  const under = once(`under ${root}`, () => flat(filesIn(root), inRepo(root) ? `${inRepo(root)}/` : '', new Map()));
  const files = new Map([...under, ...tree]), start = inRepo(file);
  if (!files.has(start)) return null;
  // a file the compiler is told to take in before the first line is one no text names: then every file there is
  const forced = args.some(arg => /^-(include|imacros)/.test(arg));
  const reachedPaths = forced ? [...files.keys()].sort() : reachedFrom(start, files);
  const twinsPaths = reachedPaths.filter(isTwinsHeaderPath);
  const nonTwinsBufs = twinsPaths.length ? reachedPaths.filter(p => !isTwinsHeaderPath(p)).map(p => files.get(p)) : null;
  const reached = reachedPaths.map(path => [
    path,
    isTwinsHeaderPath(path)
      ? sha1(scopedTwinsHeader(files.get(path), nonTwinsBufs))
      : once(`sha1 ${path}`, () => sha1(files.get(path))),
  ]);
  return sha1(JSON.stringify([
    2070, tools, clang, compiler.name, compiler.flags, cc, args, start, inRepo(root), includes.map(inRepo), reached,
    defined.map(t => [t.name, t.address]), [...matched].sort(), defined.map(t => same.get(t.name) ?? 0), routinesFrom === undefined ? null : sha1(routinesFrom),
    [...keeps].sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0)),
  ]));
}

/**
 * One file's copy with the console's stack's calls in, in `out`, made or kept from the run before (#2070).
 *   file, repo: the file, and the folder `args` and `filesTree` are from, the build's flags and files for clang's tree
 *   root, includes, compiler: what the console's compiler builds it from and with, as stackOfFile takes them
 *   defined: the twins it defines, each { name, address }; matched: the names of those proven by the same bytes;
 *     same: a Map of each one's name to how many of its first bytes `match` found the same
 *   routines, routinesFrom: a shared library's table of routines for it, and the text the table was read from
 *   addressOf(name), valueOf(name): where the original has a function, odd in Thumb code, and a value, or null
 *   clang: the version of the compiler that writes the tree, or null, with which nothing is kept
 *   keeps: the registers of r1 to r3 each shared library's function leaves as they were, by its name (withStack)
 * A copy kept is taken as it is when its key is the one it was made with (copyKey), every name it asked addressOf and
 * valueOf of still gets the answer it got, and the copy on the disk is still the one written. Answers { copy, gaps,
 * made }: the copy's path, what its stack can't hold, and whether it was made now; or { error }, when the console's
 * compiler didn't build the file.
 */
export async function stackedCopy(asked) {
  const key = copyKey(asked);
  return keptCopy(asked, key) ?? makeCopy(asked, key);
}

// where a file's copy goes, and the note of what it was made from
const copyPlace = ({ file, out }) => ({ copy: join(out, basename(file)), record: join(out, 'kept', `${basename(file)}.json`) });

// the copy kept from the run before, when it's the one this would make, or null
function keptCopy({ file, out, addressOf, valueOf = () => null }, key) {
  const { copy, record } = copyPlace({ file, out });
  if (!key || !existsSync(record) || !existsSync(copy)) return null;
  let kept = null;
  try {
    kept = JSON.parse(readFileSync(record, 'utf8'));
  } catch {}
  const asks = (list, ask) => Array.isArray(list) && list.every(([asked, answer]) => ask(asked) === answer);
  if (kept?.key !== key || !Array.isArray(kept.gaps) || !asks(kept.address, addressOf) || !asks(kept.value, valueOf) || sha1(readFileSync(copy)) !== kept.copy) return null;
  return { copy, gaps: kept.gaps, made: false };
}

/** The copy made now, asked for as stackedCopy is, with `key` what its note says it was made from, or null to keep no
 *  note, and `files` the root's, as filesIn gives them, for a caller that has them. */
export async function makeCopy({ file, repo, out, root, includes, compiler, args, filesTree, defined, matched, same = new Map(), routines = null, addressOf, valueOf = () => null, keeps = new Map(), files = null }, key) {
  const name = basename(file), { copy, record } = copyPlace({ file, out });
  const map = await stackOfFile({ file, root, includes, compiler, work: join(out, 'work', basename(file, '.c')), keeps, files });
  if (map.error) return { error: map.error };
  const text = readFileSync(file, 'utf8');
  const tree = await syntaxOf(file, repo, args, filesTree);
  // a function that isn't proven but starts as the original's does: `match` found its first bytes the same, as
  // many as its start is long, or its first instruction where it has no start, with no word loaded from beside it
  const starts = new Set(defined.filter(t => {
    const start = map.functions[t.name]?.start;
    return !matched.has(t.name) && start && !start.loads && (same.get(t.name) ?? 0) >= Math.max(start.bytes, 2);
  }).map(t => t.name));
  // each name asked after, with its answer: what the copy depends on of every other file's twins and values
  const address = new Map(), value = new Map();
  const noting = (asked, ask) => what => {
    asked.set(what, ask(what));
    return asked.get(what);
  };
  const made = withStack({ file: relative(repo, file).split('\\').join('/'), text, tree, map, matched, addressOf: noting(address, addressOf), starts, routines, valueOf: noting(value, valueOf), keeps });
  const written = `${made.header}\n#line 1 "${name}"\n${made.text}`;
  mkdirSync(out, { recursive: true });
  writeFileSync(copy, written);
  if (key) {
    mkdirSync(dirname(record), { recursive: true });
    writeFileSync(record, `${JSON.stringify({ key, copy: sha1(written), address: [...address], value: [...value], gaps: made.gaps })}\n`);
  }
  return { copy, gaps: made.gaps, made: true };
}

/**
 * What the copies of a version's files are made from, read once however many of them are asked for (#2666): `game`,
 * such as 'sonic-advance/c', whose folder is `folder`. `args` are the build's own flags and folders and `filesTree` its
 * files, both as from `repo`, for clang's tree, `out` where the copies go, and `clang` the version of the compiler that
 * writes the tree, or null, with which nothing is kept.
 * Null when there's nothing to read the stack from: no function proven by the same bytes, or no compiler named to build
 * one with. Otherwise { stale(files), each(files), copies(files) }: those of `files` whose copies aren't there or aren't
 * what they'd be now; a Map of each of `files` to its copy, as stackedCopy gives it, or a promise of it where it has to
 * be made, or null for a file with no twin, which is built as it is; and the same once all of them are made. Copies to
 * make are made several at once where the computer has the room.
 */
export async function openStacks({ game, folder, args, filesTree, out, repo, clang = null }) {
  const { readOriginal } = await import('../lib/proof-files.mjs');
  const { readProofs } = await import('../lib/proofs.mjs');
  const { versionTwins } = await import('../lib/twins.mjs');
  const { readCompiler, compilerAt } = await import('./match.mjs');
  const original = readOriginal(game), proofs = readProofs(game);
  const bytes = new Set([...(proofs?.functions ?? new Map())].filter(([, p]) => p.kind === 'bytes').map(([key]) => key.slice(0, 8)));
  if (!bytes.size || !original.compiler) return null;
  const compiler = readCompiler(original, `games/${game.split('/')[0]}/proof/original.json`);
  // the console's compilers the stack is read with are built here if they aren't yet, as match builds them: a build
  // without them would leave the stack out and say nothing, and the game would play another way, as the site's did
  // (#2507)
  const needed = [...new Set([compiler.name, ...(compiler.stretches ?? []).map(stretch => stretch.name)])].filter(name => !isCompilerBuilt(name));
  if (needed.length) withBuildTools(console.log, tools => buildCompilers(needed, console.log, tools));
  const { twinsOf, twins, named, libraries } = versionTwins(game);
  // where the original has each function, odd as its Thumb code is kept, and each value
  const addresses = new Map([...twins].filter(([, at]) => at.size === 1).map(([name, at]) => [name, [...at][0] | 1]));
  const addressOf = name => addresses.get(name) ?? null, valueOf = name => named.get(name) ?? null;
  // the routines of each library's table, for its files
  const routinesOf = new Map();
  for (const { library, files } of libraries) {
    if (!library.frames) continue;
    const table = readFileSync(library.frames, 'utf8'), { routines } = routineMap(table);
    for (const each of files) routinesOf.set(each, { routines, routinesFrom: table });
  }
  mkdirSync(out, { recursive: true });
  const keyOf = t => t.address.toString(16).toUpperCase().padStart(8, '0');
  // what each function of a shared library proven by the same bytes, the original's own code, leaves of r1 to r3, as a
  // BIOS stub leaves r2 for its swi and after it, for the calls of it in the version's files (#2120)
  const keeps = new Map(), seen = new Map(), folders = new Map();
  const filesOf = root => {
    if (!folders.has(root)) folders.set(root, filesIn(root));
    return folders.get(root);
  };
  for (const file of new Set(libraries.flatMap(l => l.files))) {
    const defined = (twinsOf.get(file) ?? []).filter(t => t.address !== null && bytes.has(keyOf(t)));
    if (!defined.length) continue;
    const map = await stackOfFile({ file, root: dirname(file), includes: [dirname(file)], compiler: compilerAt(compiler, defined[0].address), work: join(out, 'work', `library-${basename(file, '.c')}`), files: filesOf(dirname(file)) });
    if (map.error) continue;
    for (const t of defined) if (map.functions[t.name]?.leaves?.length) keeps.set(t.name, map.functions[t.name].leaves);
  }
  // what one file's copy is made from, and the key that says it, or null for a file with no twin
  const asks = new Map();
  const askOf = file => {
    if (asks.has(file)) return asks.get(file);
    const defined = (twinsOf.get(file) ?? []).filter(t => t.address !== null);
    if (!defined.length) {
      asks.set(file, null);
      return null;
    }
    // a shared library's file is built from its own folder, as match builds it
    const inside = !relative(folder, file).startsWith('..');
    const asked = {
      file, repo, out, root: inside ? folder : dirname(file), includes: inside ? [dirname(file), join(folder, 'src')] : [dirname(file)], compiler: compilerAt(compiler, defined[0].address),
      args, filesTree, clang, defined, matched: new Set(defined.filter(t => bytes.has(keyOf(t))).map(t => t.name)), addressOf, valueOf, seen, keeps, ...(routinesOf.get(file) ?? {}),
      // how many of each function's first bytes `match` found the same
      same: new Map(defined.map(t => [t.name, proofs.starts?.get(keyOf(t))?.bytes ?? 0])),
    };
    asks.set(file, { asked, key: copyKey(asked) });
    return asks.get(file);
  };
  const keptOf = file => {
    const ask = askOf(file);
    return ask && keptCopy(ask.asked, ask.key);
  };
  // in this program itself, one after another, as each holds its file's whole syntax tree
  let last = Promise.resolve();
  const makeHere = file => {
    const { asked, key } = askOf(file), making = last.then(() => makeCopy({ ...asked, files: filesOf(asked.root) }, key));
    last = making.catch(() => {});
    return making;
  };
  let threads = null;
  // one a thread didn't make is made here, where what stops it is said
  const makeThere = async file => {
    const { asked, key } = askOf(file), { root, includes, compiler: built, defined, matched, same, routines = null } = asked;
    await threads({ key, file, root, includes, compiler: built, defined, matched, same, routines });
    const kept = keptCopy(asked, key);
    return kept ? { ...kept, made: true } : makeHere(file);
  };
  const each = files => {
    const found = new Map(files.map(file => [file, keptOf(file)]));
    // the longest first, so none starts last
    const stale = files.filter(file => askOf(file) && !found.get(file)).map(file => ({ file, size: statSync(file).size })).sort((a, b) => b.size - a.size);
    // one by itself is made here, as a thread takes as long only to start, unless there are some already
    if (!threads && stale.length > 1 && buildJobs() > 1) threads = copyThreads({ repo, out, args, filesTree, addresses, named, keeps }, buildJobs());
    // a copy with no key keeps no note for this program to read it back by
    for (const { file } of stale) found.set(file, threads && askOf(file).key ? makeThere(file) : makeHere(file));
    return found;
  };
  return {
    stale: files => files.filter(file => askOf(file) && !keptOf(file)),
    each,
    async copies(files) {
      const found = each(files);
      for (const [file, copied] of found) found.set(file, await copied);
      return found;
    },
  };
}

// The threads that make copies (stack-worker.mjs), up to `most` at once, started as there's work for them, as a function
// that takes one file's work and gives a promise of its end. Each thread is handed what openStacks read (`shared`), so
// it reads none of it again, and they share one compiled compiler, which a program each would compile for itself. One
// with nothing to do rests a moment before it goes, as a check finds the files it needs one from another.
const RESTS = 3000;
function copyThreads(shared, most) {
  const waiting = [], resting = new Set();
  let threads = 0;
  const start = () => {
    threads++;
    const worker = new Worker(new URL('./stack-worker.mjs', import.meta.url), { workerData: shared });
    let doing = null, rest = null, gone = false;
    const next = () => {
      resting.delete(next);
      clearTimeout(rest);
      doing?.done();
      doing = waiting.shift() ?? null;
      if (doing) {
        worker.ref();
        worker.postMessage(doing.work);
        return;
      }
      // the program can end while a thread rests, and not while one works
      worker.unref();
      resting.add(next);
      rest = setTimeout(() => {
        resting.delete(next);
        worker.terminate();
      }, RESTS);
      rest.unref();
    };
    // one that stops leaves what it was making to the program itself, and the rest to the others
    const stop = () => {
      if (gone) return;
      gone = true;
      threads--;
      resting.delete(next);
      clearTimeout(rest);
      doing?.done();
      if (waiting.length && threads < most) start();
    };
    worker.on('message', next);
    worker.on('error', stop);
    worker.on('exit', stop);
    next();
  };
  return work => new Promise(done => {
    waiting.push({ work, done });
    const [free] = resting;
    if (free) free();
    else if (threads < most) start();
  });
}

/**
 * The game's own C files, and the shared libraries' it takes, with the console's stack, for a version made the stricter way (`game`, such as
 * 'sonic-advance/c', whose folder is `folder`): each file with a function proven by the same bytes is written
 * again under .dreamports/c/stack/, the rest kept. `args` are the build's own flags and folders and `filesTree` its files, both as from `repo`, for clang's tree.
 * Each copy is kept from the run before when nothing it's made from changed (stackedCopy), with `clang` the version of
 * the compiler that writes the tree.
 * Gives { sources, gaps, made }: the files to build, what the stack can't hold, each as a line, and the files whose
 * copies were made in this run.
 */
export async function stackSources({ own, ...version }) {
  const stacks = await openStacks(version);
  // with nothing to read the stack from, each file is built as it is
  if (!stacks) return { sources: own, gaps: [], made: [] };
  const copies = await stacks.copies(own), sources = [], gaps = [], made = [];
  for (const file of own) {
    const copied = copies.get(file);
    if (copied?.made) made.push(file);
    if (copied?.error) gaps.push(`${basename(file)}: ${copied.error}`);
    sources.push(copied?.copy ?? file);
    gaps.push(...(copied?.gaps ?? []).map(g => `${basename(file)}: ${g}`));
  }
  writeFileSync(join(version.out, 'gaps.txt'), gaps.length ? `${gaps.join('\n')}\n` : '');
  return { sources, gaps, made };
}

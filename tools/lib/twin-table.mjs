// The file of C with the table of a game's twins, kit_twin, which the build writes beside twins.h (#2778). A table takes
// each twin's address, so its file has to declare them all, and a game's main.c that held them was a line longer with
// nearly every step, where any two steps clashed. The declarations are the game's own: the headers that have them, and
// a copy of the first line of each twin's definition for one no header has.

import { basename } from 'node:path';
import { piecesIn } from '../gba/match.mjs';

/** The file's name, beside twins.h. */
export const TABLE = 'twin-table.c';

/** Whether a file of a game's writes the table itself, as each did before the build wrote it. */
export const WRITES_TABLE = /^[ \t]*TWIN_TABLE\b/m;

/** C as the game's build reads it: with the lines only the original's compiler reads, those where MATCHING is defined,
 *  blank. Any other condition's lines stay, both ways, as only the compiler can tell. */
export function asTheGameReads(text) {
  const open = [];
  return text.split('\n').map(line => {
    const [, word, rest = ''] = /^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)/.exec(line) ?? [];
    if (word?.startsWith('if')) {
      const said = rest.replace(/\/[/*].*/, '').trim();
      const matching = word === 'ifdef' ? said === 'MATCHING' : word === 'ifndef' ? false : /^defined\s*\(?\s*MATCHING\s*\)?$/.test(said);
      const not = word === 'ifndef' ? said === 'MATCHING' : /^!\s*defined\s*\(?\s*MATCHING\s*\)?$/.test(said);
      open.push({ known: matching || not, off: matching });
    } else if (word === 'endif') open.pop();
    else if (word === 'else' && open.at(-1)?.known) open.at(-1).off = !open.at(-1).off;
    return word || !open.some(each => each.off) ? line : '';
  }).join('\n');
}

const INCLUDE = /^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"/gm;
const includesOf = text => [...asTheGameReads(text).matchAll(INCLUDE)].map(([, name]) => name);

const tagsOf = said => said.match(/\b(?:struct|union)\s+[A-Za-z_]\w*/g) ?? [];

// the names a header declares a function by, or could, each that something outside every { } gives in ( ), and the
// structs those name
function declaredIn(text) {
  const { functions, rest } = piecesIn(asTheGameReads(text)), said = rest.filter(each => !each.pre && each.text.includes('(')).map(each => each.text);
  return { names: new Set([...functions.map(({ name }) => name), ...said.flatMap(each => [...each.matchAll(/\b([A-Za-z_]\w*)\s*\(/g)].map(([, name]) => name))]), tags: said.flatMap(tagsOf) };
}

// each function a file defines that others can call, as a declaration: what the game's build reads, and, for one only
// the original's compiler does, as the C library's that the kit has its own of, what that one reads
function definitionsIn(text) {
  const found = new Map();
  for (const each of [asTheGameReads(text), text]) {
    for (const { name, own, code, renames } of piecesIn(each).functions) {
      if (!own && !renames && !found.has(name)) found.set(name, `${code.slice(0, code.indexOf('{')).replace(/\b(?:extern|inline)\s+/g, '').trim()};`);
    }
  }
  return found;
}

/**
 * The table's file, for the twins twins.h lists, `listed`, from the version's files of C and headers, each a Map of its
 * path to its text, its shared libraries' among them. The first header by name that declares a twin is included, those
 * that take in twins.h, as the game's own of the console, before the others, which can rely on them.
 */
export function twinTable(listed, sources, headers) {
  const left = new Set(listed), taken = [], tags = [], types = [];
  const early = text => includesOf(text).includes('twins.h');
  const named = [...headers].map(([path, text]) => ({ name: basename(path), text })).sort((a, b) => early(b.text) - early(a.text) || (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
  for (const { name, text } of named) {
    const declared = declaredIn(text), has = [...declared.names].filter(each => left.has(each));
    if (has.length || early(text)) taken.push(name);
    if (has.length) tags.push(...declared.tags);
    for (const each of has) left.delete(each);
  }
  const copied = [], needed = [];
  // a shared library's function under a second name (../gba/match.mjs, takenAgain) is declared as the library defines it
  const again = [...sources.values()].flatMap(text => piecesIn(text).functions.filter(({ name, renames }) => renames && left.has(name)));
  for (const text of again.length ? sources.values() : []) {
    const defined = definitionsIn(text), found = again.filter(({ name, renames }) => left.has(name) && defined.has(renames));
    for (const { name, renames } of found) {
      copied.push(defined.get(renames).replace(new RegExp(`\\b${renames}\\b(?=\\s*\\()`), name));
      left.delete(name);
    }
    if (found.length) needed.push(...includesOf(text));
  }
  for (const [, text] of [...sources].sort(([a], [b]) => (basename(a) < basename(b) ? -1 : 1))) {
    const found = [...definitionsIn(text)].filter(([name]) => left.has(name));
    if (!found.length) continue;
    for (const [name, said] of found) {
      copied.push(said);
      left.delete(name);
    }
    needed.push(...includesOf(text));
    // a type the file names for itself, as for a function given to one of these
    const words = new Set(found.flatMap(([, said]) => said.match(/[A-Za-z_]\w*/g)));
    types.push(...piecesIn(asTheGameReads(text)).rest.flatMap(({ text: said }) => said.match(/\btypedef\b[^;{}]*;/g) ?? []).filter(said => words.has(/(?:\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\([^;]*|([A-Za-z_]\w*))\s*;$/.exec(said)?.slice(1).find(Boolean))));
  }
  // what the copied declarations' own files take in says what their types are
  const included = [...new Set(['twins.h', ...taken, ...needed])];
  tags.push(...copied.flatMap(tagsOf));
  return `// The table of the game's twins, from an address kept in memory to the twin to call. The build writes this, beside twins.h
// (tools/README.md, From an address to its twin), so nothing of it is kept in the repository.

// every struct a declaration names, so no header has to come after another for it
${[...new Set(tags)].sort().map(tag => `${tag};`).join('\n')}

${included.map(name => `#include "${name}"`).join('\n')}

// the twins no header declares, each as its own file defines it
${[...types, ...copied].join('\n')}

TWIN_TABLE
`;
}

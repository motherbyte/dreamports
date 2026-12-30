// The parts of an original built another way than the rest, as a library a studio was given already built was: each its
// first and last address, its compiler and its flags. Since #2872 each is a file of its own in the game's proof/:
//
//   proof/stretches/<first address>.json   { "from", "to", "name", "version", "flags" }, as the compiler's "stretches"
//                                          in proof/original.json have one
//
// so two tasks that find one each never write in the same file. The compiler's own list in original.json still counts,
// as Sonic Advance has its parts there, and what's read is all of them together. Two tasks can find the same part, or
// one inside the other's: those are taken as they are where both say the same way, as either's word is enough.

import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

export const STRETCHES = 'stretches';
/** The file a stretch read from is kept on it under this, out of the way of what it says. */
export const STRETCH_FILE = Symbol('stretch file');

/** The paths of the files of a proof/ folder that give a stretch each, in address order. */
export function stretchFiles(folder) {
  const under = join(folder, STRETCHES);
  return existsSync(under) ? readdirSync(under).filter(name => name.endsWith('.json')).sort().map(name => join(under, name)) : [];
}

/** An original.json as the tools read it, with the stretches its proof/ folder keeps in files of their own beside those
 *  it lists itself. `where` is how the folder is named to a person. */
export function withStretches(original, folder, where) {
  const files = stretchFiles(folder);
  if (!files.length) return original;
  const apart = files.map(file => {
    const name = file.slice(join(folder, STRETCHES).length + 1), at = `${where}/${STRETCHES}/${name}`;
    let found;
    try {
      found = JSON.parse(readFileSync(file, 'utf8'));
    } catch (error) {
      throw new Error(`${at} can't be read: ${error.message}`);
    }
    if (!found || typeof found !== 'object' || `${found.from}.json` !== name) throw new Error(`${at} needs one stretch of the original, { "from", "to", "name", "flags" }, and is named by its first address, "from".`);
    Object.defineProperty(found, STRETCH_FILE, { value: at });
    return found;
  });
  if (!original.compiler) throw new Error(`${where}/${STRETCHES}/ gives parts of the original another compiler, and ${where}/original.json names none for the rest: it needs "compiler" (tools/README.md, Matching the original's bytes).`);
  const listed = original.compiler.stretches ?? [];
  return { ...original, compiler: { ...original.compiler, stretches: Array.isArray(listed) ? [...listed, ...apart] : listed } };
}

const hex = address => address.toString(16).toUpperCase().padStart(8, '0');

/** A compiler's stretches as each console's readCompiler has them, in address order. Throws when two overlap and aren't
 *  built the same way, naming both. */
export function inOrder(stretches, where) {
  const sorted = [...stretches].sort((a, b) => a.from - b.from), wayOf = ({ from: _, to: __, ...way }) => JSON.stringify(way);
  sorted.forEach((one, i) => {
    for (let j = i + 1; j < sorted.length && sorted[j].from <= one.to; j++) {
      if (wayOf(one) !== wayOf(sorted[j])) throw new Error(`${where} has two of the compiler's "stretches" that overlap and are built two ways, ${hex(one.from)} to ${hex(one.to)} and ${hex(sorted[j].from)} to ${hex(sorted[j].to)}.`);
    }
  });
  return sorted;
}

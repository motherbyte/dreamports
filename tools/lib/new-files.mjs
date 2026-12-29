// The name of a file of C a branch adds (#2890). A version whose tasks are cut small, by the calls between its functions
// (part-functions.mjs), has many of them made side by side, and each starts files of C of its own so no two write in one.
// Named by what's in them alone, two tasks can choose the same, as two of The Sims did, and the second clashes once the
// first is merged. A function has its twin in one file, so a file with the address of one of its own functions in its
// name can't be another task's. Files main has already keep their names.

import { REPO } from './paths.mjs';
import { mainBase } from './clips.mjs';
import { filesAt } from './files.mjs';

/** Whether a version's tasks are cut by the calls between its functions, so many of them are made at once. */
export const cutByCalls = groups => groups.some(group => group.calls);

/** The files of C a version has where the branch started, or last took main in, by their paths in it, or null where
 *  this folder has no main to compare with. */
export function filesOnMain(version, base = mainBase(), cwd = REPO) {
  if (!base) return null;
  const folder = `games/${version}/`;
  return new Set(filesAt(base, [folder], { wants: path => path.endsWith('.c'), cwd }).all(folder).map(path => path.slice(folder.length)));
}

/** A function's address as a file's name has it: its key's first eight digits, without the program it's in. */
const addressIn = key => key.slice(0, 8);

/**
 * Each file of C that's new and has twins, with none of their addresses in its name: { file, name }, `name` what to call
 * it. `states` is every function's state (proofs.mjs, stateOf), and `had` the files main has, from filesOnMain. A
 * shared library's file isn't the version's to name.
 */
export function newWithoutAddress(states, had) {
  const keysOf = new Map();
  for (const { key, twin } of states) if (twin && !twin.file.startsWith('kit/') && !had.has(twin.file)) keysOf.set(twin.file, [...(keysOf.get(twin.file) ?? []), key]);
  return [...keysOf].filter(([file, keys]) => !keys.some(key => file.split('/').at(-1).toUpperCase().includes(addressIn(key))))
    .map(([file, keys]) => ({ file, name: `${file.replace(/\.c$/, '')}-${addressIn(keys[0])}.c` }));
}

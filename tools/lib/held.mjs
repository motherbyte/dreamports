// Which functions of the original each open task of a version holds (#3070). A task's functions are cut from the game's
// proof files (part-functions.mjs), and those change while people work: a tool learns to check more functions, the code
// map finds one, a part gets its recording. Cut again, the same task could have other functions, and somebody else be
// handed some of the ones it had. So a task keeps the functions its own issue lists for as long as it's open, whoever
// asks and whichever main they have, and only what no open task lists is cut.
//
// find and tasks read the issues, and leave a note of it in git's own folder, which every worktree of a clone
// shares and no commit takes. proofs, ready and share go by the note, so they need nothing of the forge.

import { mkdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { pieceOf } from '../../src/lib/pieces.mjs';
import { byNumber } from '../../src/lib/claims-state.mjs';
import { versionOf } from '../../src/lib/languages.mjs';
import { notesFolder } from './taking.mjs';
import { writeWhole } from './shared.mjs';

/** How the line of a part's task starts that has those of its functions with a proof, which its list leaves out. */
export const PROVEN_TOO = 'Proven already, and this task\'s too: ';

const KEY = '`([0-9A-F]{8}(?:[/@~][^`]+)?)`', OWN = new RegExp(`^- ${KEY}[^:]*, [\\d,]+ bytes: `), EACH = new RegExp(KEY, 'g');

/** The functions a task's issue lists as its own, by key, as tasks writes them: a line each with its size, and those of
 *  a part proven already in one line. */
export function listedIn(body) {
  const keys = String(body ?? '').split(/\r?\n/).flatMap(line => (line.startsWith(PROVEN_TOO) ? [...line.matchAll(EACH)].map(found => found[1]) : OWN.exec(line)?.[1] ?? []));
  return [...new Set(keys)];
}

/**
 * What the open tasks among a game's `pieces` hold in a language: [{ number, name, part, keys }], `name` the group or the
 * part the task is for and `keys` its functions, each in one task only, the one opened first where two list it. A
 * task of functions holds them from the moment it's open. A part's holds what its recording runs once somebody has it.
 */
export function heldIn(pieces, language = 'c') {
  const taken = new Set(), held = [];
  for (const piece of pieces.filter(piece => piece.state === 'open' && pieceOf(piece).language === language).sort(byNumber)) {
    const name = pieceOf(piece).name, part = !/^functions? [0-9a-f]{8}/i.test(name);
    if (part && !piece.assignees?.length) continue;
    const listed = listedIn(piece.body), keys = listed.filter(key => !taken.has(key));
    if (!listed.length) continue;
    for (const key of keys) taken.add(key);
    held.push({ number: piece.number ?? piece.id, name, part, keys });
  }
  return held;
}

/** The file a version's note is in. */
export const heldFile = (version, dir = notesFolder()) => join(dir, `held-${version.replaceAll('/', '-')}.json`);

/** Keeps what a version's open tasks hold for the tools that don't ask the forge. A note that can't be kept is only that. */
export function noteHeld(version, held, dir = notesFolder()) {
  try {
    mkdirSync(dir, { recursive: true });
    writeWhole(heldFile(version, dir), JSON.stringify(held));
  } catch {
    // the tools cut the tasks without it
  }
  return held;
}

/** What a version's open tasks held when find or tasks last asked, or none when neither has here. */
export function heldNoted(version, dir = notesFolder()) {
  try {
    const held = JSON.parse(readFileSync(heldFile(version, dir), 'utf8'));
    return Array.isArray(held) ? held.filter(task => typeof task?.name === 'string' && Array.isArray(task.keys)) : [];
  } catch {
    return [];
  }
}

/** What a version's open tasks hold, from the game's `pieces`, noted for the other tools. */
export const heldNow = (version, pieces) => noteHeld(version, heldIn(pieces, versionOf(version).language));

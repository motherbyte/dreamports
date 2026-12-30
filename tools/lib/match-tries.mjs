// What `match` remembers of the different forms of each twin, by version and function, for the advice to stop
// chasing the same bytes and prove the function by the same memory instead (#2958). For one function it keeps only the
// short marks of the twin's C that differed, in .dreamports/match/<version>/tries/<key>.json, on this computer only,
// never code or bytes of the original, so two runs of match never write over each other's functions. A file that is
// missing, damaged, or can't be read or written counts as none and never stops match.

import { existsSync, mkdirSync, readdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { LOCAL, sharedProofFolder } from './paths.mjs';
import { codeSince, markOf, readProofs } from './proofs.mjs';
import { piecesIn } from '../gba/match.mjs';

// how many different marks of one function are kept, and from how many differing forms match says to use twin
export const MOST_MARKS = 100, ADVISE_FROM = 4;

/** A function's key as a safe file name on this computer and on Windows too: keys can have @ and ~, and a program's
 *  name can have characters Windows doesn't take in a file's name. */
export function keyFile(key) {
  let name = String(key).replace(/[^A-Za-z0-9._@~-]/g, '_').replace(/[. ]+$/, '');
  if (!name) name = '_';
  if (/^(?:CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)/i.test(name)) name = `_${name}`;
  return `${name}.json`;
}

/** The file that keeps the marks of one function of a version, under `base` (.dreamports, or a test's folder). */
export const triesFile = (version, key, base = LOCAL) => join(base, 'match', version, 'tries', keyFile(key));

/** The marks kept for one function of a version; none when the file is missing or damaged. */
export function readTries(version, key, base = LOCAL) {
  try {
    const found = JSON.parse(readFileSync(triesFile(version, key, base), 'utf8'));
    const good = Array.isArray(found) && found.every(mark => typeof mark === 'string' && /^\S{1,64}$/.test(mark));
    return good ? [...new Set(found)].slice(-MOST_MARKS) : [];
  } catch {
    return [];
  }
}

// writes the marks whole under another name first, so another run never reads half a file
function writeTries(file, marks) {
  try {
    mkdirSync(dirname(file), { recursive: true });
    const part = `${file}.${process.pid}.${Math.random().toString(36).slice(2)}.part`;
    try {
      writeFileSync(part, `${JSON.stringify(marks)}\n`);
      renameSync(part, file);
    } catch (error) {
      try { rmSync(part, { force: true }); } catch {}
      throw error;
    }
    return true;
  } catch {
    return false;
  }
}

/** Adds `mark` to the forms a function's twin has differed as, keeping at most MOST_MARKS of them, and answers how
 *  many are kept, or null when the file couldn't be written. */
export function rememberTry(version, key, mark, base = LOCAL) {
  if (typeof mark !== 'string' || !/^\S{1,64}$/.test(mark)) return null;
  const marks = readTries(version, key, base);
  if (!marks.includes(mark)) {
    marks.push(mark);
    if (marks.length > MOST_MARKS) marks.splice(0, marks.length - MOST_MARKS);
    if (!writeTries(triesFile(version, key, base), marks)) return null;
  }
  return marks.length;
}

/** Forgets the forms of a function's twin that `match` remembered. */
export function forgetTries(version, key, base = LOCAL) {
  try { rmSync(triesFile(version, key, base), { force: true }); } catch {}
}

function gameHasRecording(game) {
  try {
    return readdirSync(join(sharedProofFolder(game), 'recordings')).some(name => name.endsWith('.json'));
  } catch {
    return false;
  }
}

const hasKeptMemories = (version, base = LOCAL) => existsSync(join(base, 'twin', version, 'memories.json'));

/** The command that proves a function by the same memory, as its console's twin takes it: the version, the function's
 *  key with 0x before it, and on the Game Boy Advance --memories once the version has a recording or kept memories. */
export function twinCommand({ version, game = version, console, key, base = LOCAL, gbaMemories }) {
  const memories = console === 'gba' && (gbaMemories ?? (gameHasRecording(game) || hasKeptMemories(version, base)));
  return `npm run dp -- twin ${version} 0x${key}${memories ? ' --memories' : ''}`;
}

/** The line match prints under Differs once a function's twin has taken several forms that don't give the same bytes.
 *  For a file from outside the version, `outside` says to put the C in the version's own files first. */
export function useTwinLine({ at, name, count, command, outside = false }) {
  return `  Use twin  ${at} ${name}: ${count} forms of it have differed. When its C does what the original does, stop changing it to get the same bytes,${outside ? ' put it in the version\'s own files,' : ''} and prove it by the same memory: ${command}`;
}

/** The mark of one form of a function in a file from outside the version: the function's own code as piecesIn gives it,
 *  with its name replaced by one fixed word wherever it stands as a whole word, joined with what the file holds outside
 *  every function. Null when the function isn't found, and never throws. */
export function formMark(text, name) {
  try {
    if (typeof text !== 'string' || typeof name !== 'string') return null;
    const { functions, rest } = piecesIn(text);
    const found = functions.find(fn => fn.name === name);
    if (!found) return null;
    const escaped = name.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
    const code = found.code.replace(new RegExp(`\\b${escaped}\\b`, 'g'), 'twin');
    return markOf([code, ...rest.map(piece => piece.text)].join('\n'));
  } catch {
    return null;
  }
}

/**
 * What match remembers for one run: `same(key)` forgets a function's forms, `differs({ key, name, at, mark,
 * inside, mapped, missing, gpSame })` counts one form of the version's own file and answers the line to print, or
 * null, and `outside({ text, functions })` counts the forms of a whole file from outside once all its functions were
 * compared, `functions` each { key, name, at, same, found, mapped, missing, gpSame } in the file's order, and answers
 * the lines to print, at most one for each key. `version`, `console` and `was` (codeAsItIs) are as match has them,
 * `addresses` whether --addresses was given, `base` the folder tries are kept under, and `proofs`, `changed` and
 * `gbaMemories` can be given for a test. Nothing is counted or said for a version that keeps no proofs, for a function
 * the code map has no start for, for one with a name that has no address, for one the other of -G0 and -G8 made the
 * same, or for one whose proof still holds. `differs` counts nothing with --addresses, for a twin not in the version's
 * own files, or for one whose code changed while match ran. `outside` counts with --addresses too, and counts and says
 * nothing of a key with a form in that file that is the same or found.
 */
export function matchTries({ version, game = version, console, was, addresses = false, base = LOCAL, proofs, changed, gbaMemories }) {
  if (!was) return { same() {}, differs: () => null, outside: () => [] };
  let read = false, kept;
  const proofsNow = () => {
    if (!read) {
      read = true;
      if (proofs !== undefined) kept = proofs;
      else try { kept = readProofs(version); } catch { kept = null; }
    }
    return kept;
  };
  const codeChanged = key => (changed ? changed(key) : codeSince(version, was).changed(key));
  const outside = ({ text, functions } = {}) => {
    const lines = [];
    try {
      if (typeof text !== 'string' || !Array.isArray(functions)) return lines;
      const byKey = new Map();
      for (const form of functions) {
        if (!form || typeof form.key !== 'string') continue;
        if (!byKey.has(form.key)) byKey.set(form.key, []);
        byKey.get(form.key).push(form);
      }
      for (const [key, forms] of byKey) {
        try {
          if (forms.some(form => form.same || form.found)) continue;
          const proof = proofsNow()?.functions?.get(key);
          if (proof && proof.twin === was.marks?.get(key)?.mark) continue;
          let count = null, last = null;
          for (const form of forms) {
            if (!form.mapped || form.missing || form.gpSame) continue;
            const mark = formMark(text, form.name);
            if (mark === null) continue;
            const keptCount = rememberTry(version, key, mark, base);
            if (keptCount === null) continue;
            count = keptCount;
            last = form;
          }
          if (count !== null && count >= ADVISE_FROM && last) {
            lines.push(useTwinLine({
              at: last.at, name: last.name, count, outside: true,
              command: twinCommand({ version, game, console, key, base, gbaMemories }),
            }));
          }
        } catch {}
      }
    } catch {}
    return lines;
  };
  if (addresses) return { same() {}, differs: () => null, outside };
  return {
    same(key) {
      if (!existsSync(triesFile(version, key, base))) return;
      if (codeChanged(key)) return;
      forgetTries(version, key, base);
    },
    differs({ key, name, at, mark, inside, mapped, missing = false, gpSame = false }) {
      if (!inside || !mapped || missing || gpSame) return null;
      if (typeof mark !== 'string' || !mark) return null;
      const line = proofsNow()?.functions?.get(key);
      if (line && line.twin === mark) return null;
      if (codeChanged(key)) return null;
      const count = rememberTry(version, key, mark, base);
      if (count === null || count < ADVISE_FROM) return null;
      return useTwinLine({ at, name, count, command: twinCommand({ version, game, console, key, base, gbaMemories }) });
    },
    outside,
  };
}

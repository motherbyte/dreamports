// What prove found in each recording of a version, a file for each recording since #2781, so two steps that prove
// different ones never write in the same file, and never clash:
//
//   proof/results/<recording>.json   which copy it was played on, how its frames compared, the functions that ran in
//                                    its matching frames, and, as "played", what of the original's code and data it
//                                    played there (lib/played.mjs), as sets of numbers
//
// Nothing here is a total: what the recordings come to together is added up when it's read (lib/progress.mjs), so no
// file holds a number that two steps both change. A branch from before keeps all of it in two files, progress.json and
// played.json, which are read too while it has no results/, and `npm run dp -- results --place`, which `update` runs,
// gives each recording its file. Beside results/, a version's progress.json is one `main` writes from them, for the
// launcher on the computer and whoever reads the repository, some hours behind (.github/workflows/readme.yml), and no
// tool measures with it. Everything here reads through lib/files.mjs, so a tool reads the files here or a commit's the
// same way. `own` is the version's proof/ folder, as games/sonic-advance/c/proof.

import { versionOf } from '../../src/lib/languages.mjs';

export const RESULTS = 'results', PROGRESS = 'progress.json', PLAYED = 'played.json';

/** A version's proof/ folder and its game's, which its versions share, as paths in the repository. */
export const foldersOf = version => ({ own: `games/${version}/proof`, shared: `games/${versionOf(version).game}/proof` });

/** The file of a recording's results, from its name. */
export const resultPath = (own, name) => `${own}/${RESULTS}/${name}.json`;

/** The paths of a proof/ folder's results, a file for each recording. */
export const resultFiles = (files, own) => files.all(`${own}/${RESULTS}`).filter(path => path.endsWith('.json')).sort();

export function parsed(files, path) {
  const text = files.read(path);
  if (text === null) return null;
  try {
    return JSON.parse(text);
  } catch (error) {
    throw new Error(`${path} can't be read: ${error.message}`);
  }
}

/** One recording's results from its file's JSON: { original, row, played }, `row` what progress.json had for it. */
export function resultIn({ original, played = null, ...row }) {
  return { original, row, played };
}

/** The text of a recording's results, a field to a line. */
export function resultText({ original, row, played }) {
  const line = (key, value, by = '  ') => `${by}${JSON.stringify(key)}: ${JSON.stringify(value)}`;
  const fields = [line('original', original), ...Object.entries(row).map(([key, value]) => line(key, value))];
  if (played) fields.push(`  "played": {\n${Object.entries(played).map(([key, value]) => line(key, value, '    ')).join(',\n')}\n  }`);
  return `{\n${fields.join(',\n')}\n}\n`;
}

/**
 * What a proof/ folder keeps of its recordings, as a Map of each one's name to { original, row, played }, in the names'
 * order, or null when nothing was proven yet. `played`, null where the tools don't see what ran, is { places, ran, code,
 * used }, as lib/played.mjs has them, without `code` in results from before each recording had a file, until
 * `results --place` works it out. `old` is set on what comes from those, with that played.json, or {}.
 */
export function keptResults(files, own) {
  const paths = resultFiles(files, own), under = `${own}/${RESULTS}/`;
  const byName = ([a], [b]) => (a < b ? -1 : 1);
  if (paths.length) return new Map(paths.map(path => [path.slice(under.length, -'.json'.length), resultIn(parsed(files, path))]).sort(byName));
  const progress = parsed(files, `${own}/${PROGRESS}`);
  if (!progress) return null;
  const old = parsed(files, `${own}/${PLAYED}`) ?? {};
  const kept = new Map(Object.entries(progress.recordings ?? {}).sort(byName).map(([name, row]) => {
    const used = old.content?.[name];
    const played = old.recordings?.[name] ? { places: old.places, ran: old.recordings[name], ...(used ? { used } : {}) } : null;
    return [name, { original: progress.original, row, played: old.original === progress.original ? played : null }];
  }));
  kept.old = old;
  return kept;
}

/** Each recording's row, by its name, in the order progress.json has them: what `keptResults` gives, without what was played. */
export const rowsOf = kept => Object.fromEntries([...kept ?? []].map(([name, { row }]) => [name, row]).sort(([a], [b]) => a.localeCompare(b)));

/**
 * The row a recording's file keeps once it was played again: the one it has while the new one says nothing else but
 * which of the frames that differ also differ in sound. Those move with nearly any change to a game's sound or its
 * timing, in recordings no step was about, a clip shows none of them (lib/same-proof.mjs, framesOf), and two steps that
 * each moved them clashed there. Whether the first frame that differs is heard still counts, as reports say it.
 */
export function rowKept(was, now) {
  if (!was || !now) return now;
  const bare = ({ soundDiffers, ...row }) => JSON.stringify([row, soundDiffers?.[0]?.[0] === row.differs?.[0]?.[0]]);
  return bare(was) === bare(now) ? was : now;
}

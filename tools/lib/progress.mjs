// What a version's recordings come to together, added up from each one's own file (lib/results.mjs) whenever it's read,
// and how prove writes those files. The numbers a version shows, its code played and its data used, are here alone: no
// file a pull request changes holds one (#2781).

import { mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { measure } from '../../src/lib/entries.mjs';
import { HERE } from './files.mjs';
import { REPO } from './paths.mjs';
import { copyWith } from './copies.mjs';
import { FOLLOWED, follow, followedText, followsContent, layoutOf, pack, playedOf, sameSet, totalsOf, unpack, unreachableIn } from './played.mjs';
import { cartridgeOf, parseCodeMap, prepareCopy, readCodeMap, readOriginal } from './proof-files.mjs';
import { PLAYED, PROGRESS, RESULTS, foldersOf, keptResults, parsed, resultPath, resultText, rowKept, rowsOf } from './results.mjs';

/** Each recording's row of what prove found, by its name, or none: what differs, what ran, and nothing added up. With
 *  `original`, a copy's SHA-1, only those proven on that copy. */
export const readRows = (version, files = HERE, original = null) => rowsOf([...keptResults(files, foldersOf(version).own) ?? []].filter(([, each]) => original === null || each.original === original));

/**
 * What a version's recordings come to: { original, percent, codeMap, proven, played, content, recordings }, as
 * src/lib/entries.mjs's proofOf takes it, or undefined when nothing was proven yet. `original` is another copy's when a
 * recording was proven on one. `percent`, `codeMap` and `proven` are the functions that ran in matching frames, there with
 * a code map, and `played` and `content` the code played and the data used there, on a console whose data the tools
 * follow: gameplay proven is the lower of the two (docs/STANDARD.md), so the code's share alone must not become the
 * number. A copy with no data of its own, as a PlayStation 2 program given alone, has no `content` to count.
 * It's read from `files`, those here or a commit's (lib/files.mjs), or from the version's proof/ folder, `own`, and its
 * game's, `shared`, in any others.
 */
export const currentProgress = (version, files = HERE) => progressOf(files, foldersOf(version));
export function progressOf(files, { own, shared }) {
  const kept = keptResults(files, own);
  if (!kept) return undefined;
  if (kept.old) return parsed(files, `${own}/${PROGRESS}`);
  const { sha1, console } = parsed(files, `${shared}/original.json`) ?? {};
  const original = [...kept.values()].map(each => each.original).find(each => each !== sha1) ?? sha1;
  const recordings = rowsOf(kept), map = parsed(files, `${shared}/code-map.json`);
  if (!map) return { original, recordings };
  const codeMap = { ...parseCodeMap(map), console };
  const totals = { original, ...measure(codeMap.functions.map(f => ({ address: f.key, size: f.size })), new Set(Object.values(recordings).flatMap(row => row.functions ?? []))) };
  if ([...kept.values()].some(({ played }) => played) && followsContent(codeMap)) {
    const played = playedOf(files, { own, shared });
    // a code map changed by hand, or by codemap --fill, with nothing proven since
    if (played.places !== layoutOf(codeMap).places) throw new Error(`${shared}/${FOLLOWED} is of another code map than the game has now: npm run dp -- prove works it out again.`);
    const { total, played: done, percent, content } = totalsOf(codeMap, played, unreachableIn(files, shared));
    Object.assign(totals, { played: { total, played: done, percent }, ...(content?.total ? { content } : {}) });
  }
  return { ...totals, recordings };
}

/** What a version's recordings come to as progress.json has it: each one's results on a few lines, its functions on one. */
export function progressText({ recordings, ...totals }) {
  const entries = Object.entries(recordings).map(([name, r]) => {
    const fields = Object.entries(r).map(([key, value]) => `      ${JSON.stringify(key)}: ${JSON.stringify(value)}`);
    return `    ${JSON.stringify(name)}: {\n${fields.join(',\n')}\n    }`;
  });
  const top = Object.entries(totals).map(([key, value]) => `  ${JSON.stringify(key)}: ${JSON.stringify(value)}`);
  return `{\n${[...top, `  "recordings": {\n${entries.join(',\n')}\n  }`].join(',\n')}\n}\n`;
}

/** Whether two results of a recording say the same, whichever program deflated their sets. */
function same(a, b) {
  if (!a || !b || a.original !== b.original || JSON.stringify(a.row) !== JSON.stringify(b.row) || !a.played !== !b.played) return false;
  const keys = new Set([...Object.keys(a.played ?? {}), ...Object.keys(b.played ?? {})]);
  return [...keys].every(key => (key === 'places' ? a.played[key] === b.played[key] : sameSet(a.played[key], b.played[key])));
}

/**
 * Writes what prove found of a version: `rows` each of its recordings' rows, by name, and any other recording's file
 * goes. `ran`, on a console whose instructions the tools see run, is { codeMap, cartridge, sets, used, made }: what ran in
 * the matching frames of the recordings just played (`sets`, name → set), the data they used (`used`, name → set of
 * cells) and the bytes of the functions the game made in memory in them. The others keep what their files say, while
 * the code map is the one they were played with. A file that already says the same is left as it is, as is its row when
 * only the sound of frames that differ moved (rowKept). A version from
 * before each recording had its file gets them all here. `cwd` is the repository's folder. Answers how many files changed.
 */
export function keepResults(version, { original, rows, ran = null }, { files = HERE, cwd = REPO } = {}) {
  const { own, shared } = foldersOf(version), before = keptResults(files, own);
  let changed = 0;
  const write = (path, text) => {
    if (files.read(path) === text) return;
    mkdirSync(dirname(join(cwd, path)), { recursive: true });
    writeFileSync(join(cwd, path), text);
    changed++;
  };
  const places = ran && layoutOf(ran.codeMap).places;
  let codeOf = null;
  if (ran) {
    const known = parsed(files, `${shared}/${FOLLOWED}`);
    const found = follow({ original, codeMap: ran.codeMap, cartridge: ran.cartridge, made: ran.made, before: [known, before?.old] });
    codeOf = found.codeOf;
    const alike = known && known.original === original && known.places === places && sameSet(known.code, found.followed.code) && sameSet(known.cells ?? '', found.followed.cells ?? '');
    if (!alike) write(`${shared}/${FOLLOWED}`, followedText(found.followed));
  }
  for (const [name, row] of Object.entries(rows)) {
    const was = before?.get(name) ?? null;
    let played = was?.original === original ? was.played : null;
    if (ran?.sets.has(name)) {
      const used = ran.used.get(name);
      played = { places, ran: pack(ran.sets.get(name)), code: codeOf(ran.sets.get(name)), ...(followsContent(ran.codeMap) ? { used: pack(used) } : {}) };
    } else if (ran && played?.places !== places) played = null;
    else if (ran && played && played.code === undefined) {
      const { ran: set, used } = played;
      played = { places, ran: set, code: codeOf(unpack(set, layoutOf(ran.codeMap).bytes)), ...(used === undefined ? {} : { used }) };
    }
    const now = { original, row: was?.original === original ? rowKept(was.row, row) : row, played };
    if (before?.old || !same(was, now)) write(resultPath(own, name), resultText(now));
  }
  const wanted = new Set(Object.keys(rows).map(name => resultPath(own, name)));
  for (const path of [...files.all(`${own}/${RESULTS}`), ...(files.read(`${own}/${PLAYED}`) === null ? [] : [`${own}/${PLAYED}`])]) {
    if (wanted.has(path)) continue;
    rmSync(join(cwd, path));
    changed++;
  }
  return changed;
}

/** Whether a version has results a tool hasn't given their own files yet, or that lack what following their code adds. */
export function unplaced(version, files = HERE) {
  const kept = keptResults(files, foldersOf(version).own);
  return Boolean(kept && (kept.old || [...kept.values()].some(({ played }) => played && played.code === undefined)));
}

/**
 * Gives each recording of a version from before #2781 its own file, from its progress.json and its played.json, and
 * works out what following the code adds to each, which takes the player's copy. Answers how many files changed.
 */
export async function placeResults(version) {
  const kept = keptResults(HERE, foldersOf(version).own);
  const original = readOriginal(version), codeMap = readCodeMap(version);
  const sees = codeMap && [...kept.values()].some(({ played }) => played);
  let cartridge = null;
  if (sees) {
    const copy = copyWith(original.sha1);
    if (!copy) throw new Error(`${version}'s results need your copy to go in their own files. The proof uses ${original.name}, SHA-1 ${original.sha1}: npm run dp -- rom <file>.`);
    await prepareCopy(copy.path, original.console);
    cartridge = cartridgeOf(copy.path, original.console);
  }
  return keepResults(version, { original: original.sha1, rows: rowsOf(kept), ran: sees ? { codeMap, cartridge, sets: new Map(), used: new Map(), made: new Map() } : null });
}

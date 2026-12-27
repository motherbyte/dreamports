// A step that changes a game's code and no frame has no clip to show, as a clip shows what main didn't prove
// (lib/clips.mjs): every recording comes out as main has it. Its proof stands in for the clip (docs/STANDARD.md#clips).
// `prove` keeps a record of each whole proof, `share` publishes it where a clip would go, and the pull request's check
// (tools/clips-check.mjs) reads it again and holds it to the files that would merge. A record holds hashes and counts,
// and nothing from the game.

import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { versionOf } from '../../src/lib/languages.mjs';
import { filesAt } from './files.mjs';
import { LOCAL, REPO } from './paths.mjs';
import { currentProgress, progressText } from './progress.mjs';
import { RESULTS, foldersOf } from './results.mjs';

const sha1 = text => createHash('sha1').update(text).digest('hex');
const git = (args, env = {}) => {
  const run = spawnSync('git', args, { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 28, env: { ...process.env, ...env } });
  return run.status === 0 ? run.stdout : null;
};
const proofOf = version => `${foldersOf(version).own}/${RESULTS}/`;
const gameOf = version => versionOf(version).game;

/** How a record's address ends on the previews site, which tells it from a clip's measures beside it. */
export const RECORD_END = '-same-proof.json';

/** The addresses of proof records in a text, as share's line links them: …/clips/<version>/…-same-proof.json. */
export function recordLinks(text) {
  return [...String(text).matchAll(/https:\/\/[^\s()<>"'[\]]+\/clips\/[^\s()<>"'[\]]+-same-proof\.json/g)].map(found => found[0]);
}

/** The version a record's address is of, such as sonic-advance/c, or null. */
export const versionIn = link => /\/clips\/([a-z0-9-]+(?:\/[a-z0-9-]+)?)\/[^/]+$/.exec(link)?.[1] ?? null;

/**
 * What these paths change of a game: the versions whose code they change, such as sonic-advance/c, and whether they
 * change its recordings, which every version shares and a clip always shows.
 */
export function changesOf(paths, game) {
  const versions = paths.map(path => /^games\/([a-z0-9-]+(?:\/[a-z0-9-]+)?)\/src\//.exec(path)?.[1]).filter(version => version && gameOf(version) === game);
  return { versions: [...new Set(versions)], recordings: paths.some(path => new RegExp(`^games/${game}/(?:[a-z0-9-]+/)?proof/recordings/`).test(path)) };
}

/**
 * The game's folder and the kits' as git would name them if they were committed as they are now: { game, kit }, each
 * a tree's hash, or null when git can't say. What git ignores, such as a build, is left out, as a commit leaves it.
 */
export function treesNow(version) {
  const index = join(LOCAL, 'tmp', `index-${process.pid}`);
  mkdirSync(dirname(index), { recursive: true });
  const own = { GIT_INDEX_FILE: index };
  try {
    if (git(['read-tree', 'HEAD'], own) === null || git(['add', '--all', '--', `games/${gameOf(version)}`, 'kit'], own) === null) return null;
    const tree = folder => git(['write-tree', `--prefix=${folder}/`], own)?.trim() ?? null;
    const whole = { game: tree(`games/${gameOf(version)}`), kit: tree('kit') };
    return { ...whole, played: withoutNotes(version, own) };
  } finally {
    rmSync(index, { force: true });
  }
}

/** Whether a path is a file of a game's that `main` writes by itself from the others (.github/workflows/readme.yml):
 *  its port maps, what its recordings come to together and its READMEs' table of numbers, none of which is ever played
 *  (#2774, #2781). */
export const writtenOnMain = path => /^games\/[^/]+\/(?:[^/]+\/)?(?:proof\/(?:port-map|progress)\.json|README\.md)$/.test(path);

/**
 * The game's folder as a tree without its notes, in an index of the tools' own that holds it: a note is never played,
 * so one written after a whole proof leaves the proof standing (#2053), and so does what `main` writes from the game's
 * other files (writtenOnMain), which comes in with every update. Every other file of the game still counts.
 */
function withoutNotes(version, own) {
  const game = `games/${gameOf(version)}`;
  const written = (git(['ls-files', '--', game], own) ?? '').split('\n').filter(writtenOnMain);
  if (git(['rm', '--cached', '-r', '-q', '--ignore-unmatch', '--', `${game}/notes`, ...written], own) === null) return null;
  return git(['write-tree', `--prefix=${game}/`], own)?.trim() ?? null;
}

/** The same tree of a commit, or null when git can't say. */
function playedAt(version, commit) {
  const index = join(LOCAL, 'tmp', `index-${process.pid}-at`);
  mkdirSync(dirname(index), { recursive: true });
  const own = { GIT_INDEX_FILE: index };
  try {
    return git(['read-tree', commit], own) === null ? null : withoutNotes(version, own);
  } finally {
    rmSync(index, { force: true });
  }
}

/**
 * What a version's recordings come to, as progressText has it, without what each recording's saves came to, which no frame shows: a step that only changes
 * how a game saves changes no frame, and its proof still stands in for a clip. Nor do the instructions and branch ways
 * there are to play, `played.total`, and what share of them was, which the ways the game's unreachable.json rules out
 * take out of: what was played in matching frames, `played.played`, stays, as a frame that changes changes it (#2160).
 * Nor which of the frames that differ differ in sound too, `soundDiffers`, as a frame that differs does whatever its
 * sound and a clip shows only frames that match: a frame that differs in its sound alone is one of `differs` too, and
 * counts there (#2566).
 */
export function framesOf(text) {
  try {
    const progress = JSON.parse(text);
    for (const row of Object.values(progress.recordings ?? {})) {
      delete row.saves;
      // which of the frames that differ also differ in sound, which a frame that differs does whatever its sound,
      // and no clip shows: only one outside the frames that differ, which prove never lists, would say more
      if (Array.isArray(row.soundDiffers)) {
        const differs = Array.isArray(row.differs) ? row.differs : [];
        const outside = row.soundDiffers.flatMap(([from, to]) => outsideOf(from, to, differs));
        if (outside.length) row.soundDiffers = outside;
        else delete row.soundDiffers;
      }
    }
    if (progress.played && typeof progress.played === 'object') {
      delete progress.played.total;
      delete progress.played.percent;
    }
    return JSON.stringify(progress);
  } catch {
    return text;
  }
}

// the stretches of frames from `from` to `to` that none of `stretches` holds
function outsideOf(from, to, stretches) {
  let left = [[from, to]];
  for (const [a, b] of stretches) left = left.flatMap(([x, y]) => (b < x || a > y ? [[x, y]] : [...(x < a ? [[x, a - 1]] : []), ...(b < y ? [[b + 1, y]] : [])]));
  return left;
}

/**
 * What a commit holds of a version, to hold a record to: the game's folder and the kits' as trees, what its
 * recordings come to together (lib/progress.mjs) and what main's do, each as a SHA-1 or null when there's none, whole and without their saves (`shown`, `mainsShown`), and how many recordings the game has. `main` is the commit
 * of main it's compared with.
 */
export function stateAt(version, commit, main) {
  const { own, shared } = foldersOf(version);
  const textOf = at => {
    try {
      const progress = at ? currentProgress(version, filesAt(at, [...new Set([own, shared])])) : null;
      return progress ? progressText(progress) : null;
    } catch {
      return null;
    }
  };
  const commitText = textOf(commit), mainText = textOf(main);
  const hashOf = text => (text === null ? null : sha1(text));
  const shownOf = text => (text === null ? null : sha1(framesOf(text)));
  const tree = folder => git(['rev-parse', '-q', '--verify', `${commit}:${folder}`])?.trim() ?? null;
  const recordings = (git(['ls-tree', '--name-only', `${commit}:games/${gameOf(version)}/proof/recordings/`]) ?? '').split('\n').filter(name => name.endsWith('.json')).length;
  return { trees: { game: tree(`games/${gameOf(version)}`), kit: tree('kit'), played: playedAt(version, commit) }, progress: hashOf(commitText), mains: hashOf(mainText), shown: shownOf(commitText), mainsShown: shownOf(mainText), recordings };
}

/**
 * The record of a whole proof that just ended: the version, how many recordings it played, what they came to together
 * and whether that is what main's do (`mains`, its text, or null), and the files it was a proof of.
 */
export function recordOf(version, { recordings, progress, mains }) {
  return { proof: 'dreamports', version, recordings, progress: sha1(progress), same: mains !== null && progress === mains, trees: treesNow(version) };
}

const fileOf = version => join(LOCAL, 'proofs', `${version}.json`);

export function keepRecord(record) {
  mkdirSync(dirname(fileOf(record.version)), { recursive: true });
  writeFileSync(fileOf(record.version), `${JSON.stringify(record, null, 2)}\n`);
}

/** prove's record of a version's last whole proof, or null. */
export function readRecord(version) {
  try {
    return JSON.parse(readFileSync(fileOf(version), 'utf8'));
  } catch {
    return null;
  }
}

/**
 * Why a record can't stand in for a clip of a version, as sentences, or none when it can: `state` is what the commit
 * holds (stateAt). It stands when the commit's results are main's own, and the record is a whole proof of the very
 * files the commit holds that came to them.
 * @returns {string[]}
 */
export function recordProblems(record, version, state) {
  const again = `prove it again with every recording (npm run dp -- prove ${version}), and commit what it writes`;
  if (record?.proof !== 'dreamports' || record.version !== version || !record.trees) return [`There's no record of a whole proof of ${version}: ${again}.`];
  if (state.mains === null) return [`main has no proof of ${version} yet, so there's nothing for this one to be the same as.`];
  if ((state.shown ?? state.progress) !== (state.mainsShown ?? state.mains)) return [`${proofOf(version)} isn't main's, so the step changes what the proof shows, and a clip shows that.`];
  const problems = [];
  if (record.progress !== state.progress) problems.push(`The last whole proof of ${version} didn't come out as the commit has it: ${again}.`);
  // the game's files as they were, or all of them but its notes, which nothing plays (#2053). A record from before
  // that has no such tree, and is held to every file as it was
  const sameGame = record.trees.game === state.trees.game || (Boolean(record.trees.played) && record.trees.played === state.trees.played);
  if (!sameGame || record.trees.kit !== state.trees.kit) problems.push(`The game's files or its console's kit aren't as they were when ${version} was last proven whole: ${again}.`);
  if (record.recordings !== state.recordings) problems.push(`The proof played ${record.recordings} recordings and the game has ${state.recordings}: ${again}.`);
  return problems;
}

/** The record's line for the pull request, under Clips, with the address share gave it. */
export function recordLines(title, record, url) {
  return `No frame changed: all ${record.recordings} recordings of ${title} came out as main has them, so there's no clip of it. [The record of that proof](${url})`;
}

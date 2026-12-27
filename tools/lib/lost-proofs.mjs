// The proofs main has of a version and a branch no longer does (#2714). A line goes from proofs.json by itself, with
// nothing in the file to show for it: once a function's file or a header of it changes, its line is of other code, and
// `match` finding its twin comes out as other bytes then takes the line out, one by the same memory too, which only
// `twin` puts back. So the lines still there can all hold while a proof is lost, and only main's say which. What's
// compared is main where the branch started, or where it last took main in (clips.mjs, mainBase): a function main
// proved since isn't one the branch lost. A twin taken out on purpose is listed as `removed` in the version's
// proofs.json, which `npm run dp -- proofs <version> --removed <function>` writes, so the pull request shows it.

import { REPO } from './paths.mjs';
import { mainBase } from './clips.mjs';
import { filesAt } from './files.mjs';
import { keptProofs } from './proof-pieces.mjs';
import { KINDS, parseProofs, PROOFS } from './proofs.mjs';

/** The consoles whose function check starts calls from memories of play (`twin --memories`). */
const FROM_PLAY = ['gba', 'nes', 'ps1', 'ps2'];
/** The consoles whose function check names a function by its twin or its contract, and not by its key. */
const BY_TWIN = ['nes', 'snes', 'gb', 'gbc'];
/** How many calls `twin` makes when nobody says how many. */
const CALLS = 2000;

/** A version's proofs as a commit of main has them, as parseProofs gives them, or null where it has none to read. */
export function proofsOnMain(version, base = mainBase(), cwd = REPO) {
  if (!base) return null;
  const folder = `games/${version}/proof`;
  try {
    const kept = keptProofs(filesAt(base, [`${folder}/${PROOFS}`, `${folder}/proofs`], { cwd }), folder);
    return kept && parseProofs(kept);
  } catch {
    return null;
  }
}

/**
 * Each function `main` keeps as proven and `kept` has no line for, both as readProofs gives them: { key, line, state },
 * `line` main's and `state` the function's as it is here, from `states` by key. Left out are a function listed as
 * removed that has no twin, one the code map no longer has, as there's nothing left to prove of it, and every one
 * when the two are proofs of different copies. A line that's there and no longer holds isn't lost: it says so itself.
 */
export function lostProofs({ main, kept, states }) {
  if (!main || main.original !== kept.original) return [];
  return [...main.functions].filter(([key]) => !kept.functions.has(key) && states.has(key))
    .map(([key, line]) => ({ key, line, state: states.get(key) }))
    .filter(({ key, state }) => state.twin || !kept.removed?.has(key));
}

/** The command that proves a function again, by the kind of proof main has of it: `recorded` says whether its game has
 *  a recording to take memories of play from. */
export function provesAgain(version, console, { key, line, state }, { recorded = false } = {}) {
  const named = BY_TWIN.includes(console) && state.twin ? state.twin.name : `0x${key}`;
  if (line.kind === 'bytes') return `npm run dp -- match ${version} ${named}`;
  const [[seed, calls] = [null, line.calls], ...more] = line.runs ?? [];
  return [
    `npm run dp -- twin ${version} ${named}`,
    ...(calls > CALLS ? [`--calls ${calls}`] : []), ...(seed === null ? [] : [`--seed ${seed}`]),
    ...(recorded && FROM_PLAY.includes(console) ? ['--memories'] : []),
  ].join(' ') + (more.length ? `, and again with ${more.map(([each, some]) => `--seed ${each} --calls ${some}`).join(', ')},` : '');
}

/** What `proofs --check` says of a lost proof, as a sentence or two. */
export function lostText(version, console, lost, options) {
  const { key, line, state } = lost, again = provesAgain(version, console, lost, options);
  const said = `${version}: ${key}${state.twin ? `, ${state.twin.name} in ${state.twin.file},` : ''} is proven on main by ${KINDS[line.kind]} and`;
  if (!state.twin) return `${said} has no twin here any more. If its twin was taken out on purpose, npm run dp -- proofs ${version} --removed 0x${key} says so. If not, write it again, and ${again} proves it.`;
  if (state.why === 'stop') return `${said} has a stop in its twin here. Once that path is written, ${again} proves it again.`;
  return `${said} has no proof here any more. ${again} proves it again.`;
}

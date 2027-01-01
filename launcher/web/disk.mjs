// What the launcher in a browser finds on its disk when it starts: the games the site has, what's said of each, the
// pictures and recordings of their cards, and the labels behind them. Small words go along; the rest is an address.
//
// SPDX-License-Identifier: MIT

import { readFileSync, readdirSync, rmSync, statSync } from 'node:fs';
import { join } from 'node:path';
import { parse } from 'yaml';
import { LOCAL, REPO } from '../../tools/lib/paths.mjs';
import { gameModuleMeta } from '../../tools/lib/c.mjs';
import { gamesAsTheyAre } from '../games-now.mjs';
import { gameFolderFor } from '../build.mjs';
import { buildProofSnapshot } from '../sign.mjs';
import { webGames } from './build.mjs';

/** What the launcher is started with for that disk (launcher.js). */
export const ARGS = ['--allow-unsigned', '--modules-dir', '/modules', '--media-dir', '/public/media', '--profile', '/profile'];

// Sonic Advance's extras by the names its page kept them under, from before #3090
const OLD_EXTRAS = { 'sonic-advance': { 'onsoku.widescreen': 'widescreen', 'onsoku.rushBoost': 'rush-boost', 'onsoku.boostMode': 'boost-mode', 'onsoku.sa2Tricks': 'mid-air-tricks', 'onsoku.fixBugs': 'bug-fixes' } };

const titleIn = id => parse(/^---\r?\n([^]*?)\r?\n---/.exec(readFileSync(join(REPO, 'games', id, 'entry.md'), 'utf8'))[1]).title;

/** `{ text: [[path, words]], links: [[path, address, size]], games }`, `games` as store.js brings over what was kept before. */
export async function webDisk({ gamesDir = null, only = null } = {}) {
  const work = join(LOCAL, 'launcher', 'web', 'numbers');
  if (!gamesDir) rmSync(work, { recursive: true, force: true });
  const from = gamesDir ?? gamesAsTheyAre(join(REPO, 'games'), work);
  const text = [], links = [], games = {};
  for (const id of webGames().filter(id => !only || only.includes(id))) {
    text.push([`/modules/${id}.so`, id], [`/modules/${id}.entry.md`, readFileSync(join(REPO, 'games', id, 'entry.md'), 'utf8')]);
    const proof = buildProofSnapshot(join(from, id), id);
    if (proof) text.push([`/modules/${id}.proof.json`, `${JSON.stringify(proof)}\n`]);
    const meta = await gameModuleMeta(gameFolderFor(id));
    games[id] = { title: titleIn(id), versions: Object.fromEntries(meta.copies.flatMap(copy => copy.versions).map(version => [version.sha1, version.name])), extras: OLD_EXTRAS[id] ?? {} };
  }
  text.push(['/public/labels/labels.json', readFileSync(join(REPO, 'public/labels/labels.json'), 'utf8')]);
  for (const name of readdirSync(join(REPO, 'public/media')).sort()) {
    if (/-share\.png$/.test(name)) continue;
    links.push([`/public/media/${name}`, `/media/${name}`, statSync(join(REPO, 'public/media', name)).size]);
  }
  return { text, links, games };
}

// What the launcher in a browser finds on its disk when it starts: the games the site has, what's said of each, the
// pictures and recordings of their cards, and the labels behind them. Small words go along; the rest is an address.
//
// SPDX-License-Identifier: MIT

import { readFileSync, readdirSync, statSync } from 'node:fs';
import { join } from 'node:path';
import { REPO } from '../../tools/lib/paths.mjs';
import { webGames } from './build.mjs';

/** What the launcher is started with for that disk (launcher.js). */
export const ARGS = ['--allow-unsigned', '--modules-dir', '/modules', '--entries-dir', '/games', '--media-dir', '/public/media', '--profile', '/profile'];

/** `{ text: [[path, words]], links: [[path, address, size]] }`. */
export function webDisk() {
  const text = [], links = [];
  for (const id of webGames()) {
    text.push([`/modules/${id}.so`, id], [`/games/${id}/entry.md`, readFileSync(join(REPO, 'games', id, 'entry.md'), 'utf8')]);
  }
  text.push(['/public/labels/labels.json', readFileSync(join(REPO, 'public/labels/labels.json'), 'utf8')]);
  for (const name of readdirSync(join(REPO, 'public/media')).sort()) {
    if (/-share\.png$/.test(name)) continue;
    links.push([`/public/media/${name}`, `/media/${name}`, statSync(join(REPO, 'public/media', name)).size]);
  }
  return { text, links };
}

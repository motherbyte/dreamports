// The games' folders with their numbers as the code and the results make them now, for whatever reads them from the files:
// the launcher on a computer and the one on the site (web/disk.mjs).
//
// SPDX-License-Identifier: MIT

import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, symlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { currentProgress } from '../tools/lib/progress.mjs';
import { currentPortMap } from '../tools/portmap.mjs';

/**
 * gamesDir, or when a port map kept in it is behind the game's code, or a progress.json behind its recordings' results,
 * as `main` writes those some hours after (tools/portmap.mjs, tools/results.mjs), a copy of it with them made again: the
 * website's numbers are the code's and the results' own, and the launcher reads its from the files. `made` gives a
 * version's of each, as it is now.
 */
export function gamesAsTheyAre(gamesDir, work, made = { 'port-map.json': currentPortMap, 'progress.json': currentProgress }) {
  const behind = new Map();
  for (const game of readdirSync(gamesDir)) {
    for (const version of [game, `${game}/c`]) {
      for (const [name, make] of Object.entries(made)) {
        const kept = join(gamesDir, version, 'proof', name), now = make(version);
        if (now && (!existsSync(kept) || JSON.stringify(JSON.parse(readFileSync(kept, 'utf8'))) !== JSON.stringify(now))) behind.set(version, { ...behind.get(version), [name]: now });
      }
    }
  }
  if (!behind.size) return gamesDir;
  const folder = join(work, 'games-now');
  mkdirSync(folder, { recursive: true });
  // a folder's files copied and the folders in it linked, but the ones this changes something under
  const lay = (from, to, own) => {
    mkdirSync(to, { recursive: true });
    for (const entry of readdirSync(from, { withFileTypes: true })) {
      if (own.includes(entry.name)) continue;
      if (entry.isFile()) cpSync(join(from, entry.name), join(to, entry.name));
      else symlinkSync(join(from, entry.name), join(to, entry.name), 'junction');
    }
  };
  const games = new Set([...behind.keys()].map(version => version.split('/')[0]));
  lay(gamesDir, folder, [...games]);
  for (const game of games) {
    lay(join(gamesDir, game), join(folder, game), ['proof', 'c']);
    if (existsSync(join(gamesDir, game, 'c'))) lay(join(gamesDir, game, 'c'), join(folder, game, 'c'), ['proof']);
    for (const version of [game, `${game}/c`]) {
      const proof = join(gamesDir, version, 'proof');
      if (existsSync(proof)) lay(proof, join(folder, version, 'proof'), []);
      if (behind.has(version)) {
        mkdirSync(join(folder, version, 'proof'), { recursive: true });
        for (const [name, now] of Object.entries(behind.get(version))) writeFileSync(join(folder, version, 'proof', name), JSON.stringify(now));
      }
    }
  }
  return folder;
}

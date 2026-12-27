// npm run dp -- results [<version>] [--write | --place | --check]: what a version's recordings come to together, added up
// from each one's own file in its proof/results/ (lib/progress.mjs). Without a version it does every one that has any.
//
// With --write it writes that as the version's proof/progress.json, for the launcher on the computer and whoever reads
// the repository. `main` writes those by itself (.github/workflows/readme.yml), so pull requests leave them alone and
// can't conflict over them, as with the port maps (#2774, #2781), and no tool measures with one.
//
// With --place it gives each recording its file in a version from before #2781, whose results were all in its
// progress.json and its played.json, which takes your copy of the game. `update` runs it. With --check it writes nothing
// and fails when a version still has them there or its results can't be added up, which `npm run check` uses.

import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { percentText } from '../src/lib/entries.mjs';
import { REPO } from './lib/paths.mjs';
import { currentProgress, placeResults, progressText, readRows, unplaced } from './lib/progress.mjs';
import { proofVersions } from './lib/proof-files.mjs';
import { PROGRESS, foldersOf } from './lib/results.mjs';

export async function run(args) {
  const [write, place, check] = ['--write', '--place', '--check'].map(flag => args.includes(flag));
  const named = args.filter(arg => !arg.startsWith('--'));
  const versions = named.length ? named : proofVersions().filter(version => Object.keys(readRows(version)).length);
  if (place) {
    for (const version of versions.filter(each => unplaced(each))) {
      const changed = await placeResults(version);
      console.log(`Each recording of ${version} has its results in a file of its own now, in ${foldersOf(version).own}/results/: ${changed} file${changed === 1 ? '' : 's'} changed.`);
    }
    return 0;
  }
  const old = versions.filter(version => unplaced(version));
  if (check && old.length) throw new Error(`${old.join(' and ')} ${old.length === 1 ? 'has' : 'have'} results from before each recording had a file of its own: npm run dp -- results --place puts them there.`);
  for (const version of versions) {
    const progress = currentProgress(version);
    if (!progress) throw new Error(`${foldersOf(version).own}/results/ has nothing yet: npm run dp -- prove ${version} writes it.`);
    if (check) continue;
    const { recordings, percent, played, content } = progress, count = Object.keys(recordings).length;
    if (!write) {
      console.log(`${version}: ${count} recording${count === 1 ? '' : 's'}${percent === undefined ? '' : `, whose matching frames ran functions that make ${percentText(percent)} of the code`}${played ? `, ${played.played} of ${played.total} instructions and branch ways played` : ''}${content ? ` and ${content.read} of ${content.total} cells of data used` : ''}.`);
      continue;
    }
    const where = `${foldersOf(version).own}/${PROGRESS}`, file = join(REPO, where), text = progressText(progress);
    if (existsSync(file) && readFileSync(file, 'utf8') === text) {
      console.log(`${where} was already up to date.`);
      continue;
    }
    mkdirSync(dirname(file), { recursive: true });
    writeFileSync(file, text);
    console.log(`Written: ${where}.`);
  }
  if (check) console.log('Every version\'s results add up, each recording\'s in a file of its own.');
  return 0;
}

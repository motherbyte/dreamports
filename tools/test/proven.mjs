// What a made-up game's recordings came to, for the tests that read what prove wrote: added up from each recording's
// own file, as every tool does (lib/progress.mjs).
import { readPlayed, readUnreachable, totalsOf } from '../lib/played.mjs';
import { currentProgress } from '../lib/progress.mjs';
import { readCodeMap } from '../lib/proof-files.mjs';

/** A version's recordings and what they come to, or no recordings with nothing proven yet. */
export const provenNow = version => currentProgress(version) ?? { recordings: {} };

/** What of the original's code and data those played: { percent, units: { total, played }, cells }, or {} when nothing
 *  says what ran. On a console whose data the tools don't follow, only this says it, as gameplay proven leaves it out. */
export function playedNow(version) {
  const codeMap = readCodeMap(version), played = readPlayed(version);
  if (!codeMap || !played.places) return {};
  const { percent, total, played: done, content } = totalsOf(codeMap, played, readUnreachable(version));
  return { percent, units: { total, played: done }, cells: content };
}

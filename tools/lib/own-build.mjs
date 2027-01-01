// A build in a folder of its own. match and twin build a file of C under a name made from the file's, and two of them
// on one file at the same moment would write over each other's and read the wrong one back (#3086). So each builds in
// a folder nobody else has, with the same file names, as some compilers write them in what they make, and what it
// built is moved to the place a person reads it, each file whole, once it has been read.

import { mkdirSync, mkdtempSync, readdirSync, renameSync, rmSync } from 'node:fs';
import { basename, dirname, join } from 'node:path';

/** Gives what `build(own)` gives, `own` the name to build under in place of `work`, `<work>.s` and the like: the same
 *  name in a folder of its own. The files it leaves there end beside `work`, over an earlier build's. */
export async function inOwnFolder(work, build) {
  const place = dirname(work);
  mkdirSync(place, { recursive: true });
  const own = mkdtempSync(join(place, 'own-'));
  try {
    return await build(join(own, basename(work)));
  } finally {
    for (const entry of readdirSync(own, { withFileTypes: true })) {
      if (!entry.isFile()) continue;
      // Windows refuses to move a file over one another program has open: that one is only to read, so it's left
      try { renameSync(join(own, entry.name), join(place, entry.name)); } catch {}
    }
    rmSync(own, { recursive: true, force: true });
  }
}

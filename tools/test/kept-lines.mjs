// A made-up version's proofs, for the tests that prove its functions through the tools everyone runs.

import { join } from 'node:path';
import { HERE } from '../lib/files.mjs';
import { proofFolder } from '../lib/paths.mjs';
import { keptProofs, pieceOf } from '../lib/proof-pieces.mjs';

/** Every line a version keeps as proven, as the files have it, in the order of the functions' keys. */
export const keptLines = version => keptProofs(HERE, `games/${version}/proof`).functions.sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0));

/** The file that keeps the proofs of the twins in one of a version's files of C, such as src/game.c. */
export const pieceFile = (version, source) => join(proofFolder(version), 'proofs', pieceOf(source));

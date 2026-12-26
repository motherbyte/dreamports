// The repository's files as a tool reads them: as they are here, or as another commit has them (commitReader in
// pull-request.mjs), each by its path in the repository, with /.

import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { join, posix } from 'node:path';
import { REPO } from './paths.mjs';

/**
 * The files as they are here: `read(path)` a file's text, or null, `list(folder)` the names of the files in a folder,
 * and `all(folder)` the path of every file in it and in the folders inside it.
 */
export const HERE = {
  read: path => (existsSync(join(REPO, path)) ? readFileSync(join(REPO, path), 'utf8') : null),
  list: folder => (existsSync(join(REPO, folder)) ? readdirSync(join(REPO, folder), { withFileTypes: true }).filter(entry => entry.isFile()).map(entry => entry.name) : []),
  all: folder => (existsSync(join(REPO, folder)) ? readdirSync(join(REPO, folder), { withFileTypes: true }) : [])
    .flatMap(entry => (entry.isDirectory() ? HERE.all(posix.join(folder, entry.name)) : [posix.join(folder, entry.name)])),
};

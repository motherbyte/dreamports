// The repository's files as a tool reads them: as they are here, or as another commit has them, each by its path in
// the repository, with /.

import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { join, posix } from 'node:path';
import { REPO } from './paths.mjs';

/**
 * The files of a folder of this computer: `read(path)` a file's text, or null, `list(folder)` the names of the files in
 * a folder, and `all(folder)` the path of every file in it and in the folders inside it.
 */
export function filesIn(root) {
  const entries = folder => (existsSync(join(root, folder)) ? readdirSync(join(root, folder), { withFileTypes: true }) : []);
  const all = folder => entries(folder).flatMap(entry => (entry.isDirectory() ? all(posix.join(folder, entry.name)) : [posix.join(folder, entry.name)]));
  return {
    read: path => (existsSync(join(root, path)) ? readFileSync(join(root, path), 'utf8') : null),
    list: folder => entries(folder).filter(entry => entry.isFile()).map(entry => entry.name),
    all,
  };
}

/** The repository's files as they are here. */
export const HERE = filesIn(REPO);

/**
 * The files a commit has under `targets`, in the same three ways, or none when git can't say. All of them are read at
 * once, so `wants(path)` leaves out the ones nobody asks for. `cwd` is the repository's folder.
 */
export function filesAt(commit, targets, { wants = () => true, cwd = REPO } = {}) {
  const files = new Map();
  const listed = spawnSync('git', ['ls-tree', '-r', '-z', '--full-tree', commit, '--', ...targets], { cwd, encoding: 'utf8', maxBuffer: 2 ** 28 });
  const entries = [];
  for (const row of listed.status === 0 ? listed.stdout.split('\0').filter(Boolean) : []) {
    const tab = row.indexOf('\t');
    if (tab < 0) continue;
    const [mode, type, oid] = row.slice(0, tab).split(' ');
    if (type === 'blob' && mode && wants(row.slice(tab + 1))) entries.push([row.slice(tab + 1), oid]);
  }
  if (entries.length) {
    const oids = [...new Set(entries.map(([, oid]) => oid))];
    const batched = execFileSync('git', ['cat-file', '--batch'], { cwd, input: `${oids.join('\n')}\n`, maxBuffer: 2 ** 28, stdio: ['pipe', 'pipe', 'ignore'] });
    const blobs = new Map();
    let pos = 0;
    for (const oid of oids) {
      const nl = batched.indexOf(10, pos);
      if (nl < 0) break;
      const parts = batched.subarray(pos, nl).toString('utf8').split(' ');
      pos = nl + 1;
      if (parts[1] === 'missing') continue;
      const size = Number(parts[2]);
      blobs.set(oid, batched.subarray(pos, pos + size).toString('utf8'));
      pos += size + 1;
    }
    for (const [path, oid] of entries) if (blobs.has(oid)) files.set(path, blobs.get(oid));
  }
  const under = folder => {
    const prefix = `${folder.replace(/\/$/, '')}/`;
    return [...files.keys()].filter(path => path.startsWith(prefix)).map(path => [path, path.slice(prefix.length)]);
  };
  return {
    read: path => files.get(path) ?? null,
    list: folder => under(folder).map(([, name]) => name).filter(name => !name.includes('/')),
    all: folder => under(folder).map(([path]) => path),
  };
}

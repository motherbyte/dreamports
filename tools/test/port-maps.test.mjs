// The port maps are made from the code, wherever it's read from, and the ones the repository keeps are main's to write
// (tools/portmap.mjs, #2774).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, lstatSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { test } from 'node:test';
import { gamesAsTheyAre } from '../../launcher/games-now.mjs';
import { HERE } from '../lib/files.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { proofVersions } from '../lib/proof-files.mjs';
import { commitReader, proofAt } from '../lib/pull-request.mjs';
import { currentPortMap, localPortMap, portMap } from '../portmap.mjs';
import { readProof } from '../readme.mjs';
import { readProofs } from '../lib/proofs.mjs';

test('a port map comes out the same from the files here and from files read by their paths, as a commit\'s are', () => {
  const versions = proofVersions().filter(version => currentPortMap(version));
  assert.ok(versions.length);
  // not HERE itself, so each file is found by its path in the repository
  const byPath = { ...HERE };
  for (const version of versions) assert.deepEqual(portMap(version, byPath), portMap(version), version);
});

test('a function proven as part of a routine\'s run is named in the port map as the routine is', () => {
  // a function with a name of its own beside its address, as an IOP module's, is named by that alone
  for (const version of proofVersions().filter(each => currentPortMap(each) && readProofs(each))) {
    const map = portMap(version), named = new Set([...map.functions, ...map.stops].map(([key]) => key));
    assert.deepEqual([...readProofs(version).functions.keys()].filter(key => !key.includes('@') && !named.has(key)), [], version);
  }
});

test('a commit\'s numbers come from its own code, whatever port map it keeps', () => {
  const version = proofVersions().find(each => currentPortMap(each)?.functions.length && HERE.read(`games/${each}/proof/libraries.json`) === null);
  const files = commitReader('HEAD', version), now = proofAt(version, files);
  assert.ok(now.ported.named > 0);
  const stale = { ...files, read: path => (path.endsWith('/port-map.json') ? '{"functions": []}' : files.read(path)) };
  assert.deepEqual(proofAt(version, stale).ported, now.ported);
  // with the code gone, nothing is ported
  const empty = { ...files, all: folder => (folder === `games/${version}` ? [] : files.all(folder)) };
  assert.equal(proofAt(version, empty).ported.named, 0);
  // a commit from before the version started has no port map, and so no numbers of it
  assert.equal(currentPortMap(version, { ...files, read: path => (path.endsWith('/index.html') ? null : files.read(path)) }), undefined);
});

test('portmap leaves the repository\'s own alone, and says where it wrote', () => {
  const version = proofVersions().find(each => currentPortMap(each) && existsSync(join(REPO, 'games', each, 'proof', 'port-map.json')));
  const kept = join(REPO, 'games', version, 'proof', 'port-map.json'), before = lstatSync(kept).mtimeMs;
  const run = spawnSync(process.execPath, ['tools/dp.mjs', 'portmap', version], { cwd: REPO, encoding: 'utf8' });
  assert.equal(run.status, 0, run.stderr);
  assert.ok(run.stdout.includes(`Written: .dreamports/port-maps/${version}.json`), run.stdout);
  assert.equal(lstatSync(kept).mtimeMs, before);
  assert.deepEqual(JSON.parse(readFileSync(localPortMap(version), 'utf8')), portMap(version));
  assert.equal(readProof(version).ported.named, portMap(version).functions.length);
});

test('the launcher is compared with the website on port maps and results as they are now', () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const work = mkdtempSync(join(LOCAL, 'tmp', 'port-maps-'));
  try {
    const games = join(work, 'games');
    const put = (path, text) => { mkdirSync(dirname(join(games, path)), { recursive: true }); writeFileSync(join(games, path), text); };
    const kept = { functions: [['08000000', 'src/a.c:1']] }, now = { functions: [['08000000', 'src/a.c:9']] };
    put('one/entry.md', 'one');
    put('one/c/src/a.c', 'code');
    put('one/c/proof/progress.json', '{}');
    put('one/proof/original.json', '{}');
    put('one/c/proof/port-map.json', JSON.stringify(kept));
    put('two/entry.md', 'two');
    // as the code makes it, the folder itself will do
    assert.equal(gamesAsTheyAre(games, work, { 'port-map.json': version => (version === 'one/c' ? kept : undefined) }), games);
    const fresh = gamesAsTheyAre(games, work, { 'port-map.json': version => (version === 'one/c' ? now : undefined), 'progress.json': version => (version === 'one/c' ? { percent: 1 } : undefined) });
    const read = path => readFileSync(join(fresh, path), 'utf8');
    assert.deepEqual(JSON.parse(read('one/c/proof/port-map.json')), now);
    assert.deepEqual([read('one/entry.md'), read('one/c/src/a.c'), JSON.parse(read('one/c/proof/progress.json')), read('one/proof/original.json'), read('two/entry.md')], ['one', 'code', { percent: 1 }, '{}', 'two']);
    assert.deepEqual(JSON.parse(readFileSync(join(games, 'one/c/proof/port-map.json'), 'utf8')), kept);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

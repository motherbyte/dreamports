// Tests of the parts of an original built another way, a file each (../lib/stretches.mjs). npm run check runs them.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { readCompiler as gba } from '../gba/match.mjs';
import { readCompiler as n64 } from '../n64/match.mjs';
import { readCompiler as ps1 } from '../ps1/match.mjs';
import { readCompiler as ps2, wayAt } from '../ps2/match.mjs';
import { stretchFiles, withStretches } from '../lib/stretches.mjs';

const WHERE = 'games/made-up/proof';
const inFolder = work => {
  const folder = mkdtempSync(join(tmpdir(), 'dreamports-stretches-'));
  try {
    work(folder, (name, stretch) => {
      mkdirSync(join(folder, 'stretches'), { recursive: true });
      writeFileSync(join(folder, 'stretches', `${name}.json`), typeof stretch === 'string' ? stretch : JSON.stringify(stretch));
    });
  } finally {
    rmSync(folder, { recursive: true, force: true });
  }
};
const SONY = { name: 'ee-gcc', version: '2.9-ee-991111-01', flags: ['-O2', '-G0'] };
const GAME = { compiler: { name: 'sn-gcc', version: '2.95.2-273a', flags: ['-O2', '-G0'] } };

test('each part of an original built another way is read from its own file, beside those original.json lists', () => inFolder((folder, put) => {
  assert.equal(withStretches(GAME, folder, WHERE), GAME, 'a game with none is as it was');
  put('001F1558', { from: '001F1558', to: '001F15EF', ...SONY });
  put('00100000', { from: '00100000', to: '001000FF', name: 'sn-gcc', flags: ['-O0'] });
  assert.deepEqual(stretchFiles(folder).map(file => file.slice(-13)), ['00100000.json', '001F1558.json']);
  const listed = { compiler: { ...GAME.compiler, stretches: [{ from: '00200000', to: '002000FF', name: 'sn-gcc', flags: ['-O2', '-G8'] }] } };
  const compiler = ps2(withStretches(listed, folder, WHERE), WHERE);
  assert.deepEqual([0x100000, 0x1F15EF, 0x1F15F0, 0x200010].map(address => wayAt(compiler, address).flags.join(' ')), ['-O0', '-O2 -G0', '-O2 -G0', '-O2 -G8']);
  assert.equal(wayAt(compiler, 0x1F1558).name, 'ee-gcc');
  assert.equal(listed.compiler.stretches.length, 1, 'what it was given stays as it was');
}));

test('a file that isn\'t a stretch, or is named for another address, is said by its name', () => {
  for (const [text, said] of [['not JSON', /stretches\/001F1558\.json can't be read/], ['null', /001F1558\.json needs one stretch/], [{ from: '001F1560', to: '001F15EF', ...SONY }, /001F1558\.json needs one stretch/]]) {
    inFolder((folder, put) => {
      put('001F1558', text);
      assert.throws(() => withStretches(GAME, folder, WHERE), said);
    });
  }
  inFolder((folder, put) => {
    put('001F1558', { from: '001F1558', to: '001F15EF', ...SONY });
    assert.throws(() => withStretches({}, folder, WHERE), /needs "compiler"/);
  });
});

test('two parts that overlap are taken where they say the same way, and refused where they don\'t, on every console', () => {
  const games = [
    [gba, { name: 'agbcc', flags: ['-O2'] }, { name: 'old_agbcc', flags: ['-O2'] }, '08000000'],
    [ps1, { name: 'gcc', version: '2.7.2', flags: ['-O2'] }, { name: 'gcc', flags: ['-O1'] }, '80010000'],
    [ps2, GAME.compiler, SONY, '001F0000'],
    [n64, { name: 'ido', version: '5.3', flags: ['-O2'] }, { name: 'ido', flags: ['-O1'] }, '80010000'],
  ];
  for (const [read, compiler, way, from] of games) {
    const at = by => (parseInt(from, 16) + by).toString(16).toUpperCase().padStart(8, '0');
    const wide = { from: at(0), to: at(0xFFF), ...way }, within = { from: at(0x100), to: at(0x1FF), ...way }, after = { from: at(0x800), to: at(0x8FF), ...way };
    assert.equal(read({ compiler: { ...compiler, stretches: [after, within, wide] } }, WHERE).stretches.length, 3);
    // one past another inside the same wide part, which the one just before it doesn't reach
    assert.throws(() => read({ compiler: { ...compiler, stretches: [wide, within, { ...after, flags: ['-O3'] }] } }, WHERE), new RegExp(`built two ways, ${at(0)} to ${at(0xFFF)} and ${at(0x800)} to ${at(0x8FF)}`));
  }
});

test('two branches that each add a part next to the other\'s merge with nothing to settle (#2872)', () => inFolder((folder, put) => {
  const git = (...args) => execFileSync('git', ['-c', 'user.name=t', '-c', 'user.email=t@example.com', '-c', 'commit.gpgsign=false', '-c', 'core.hooksPath=/dev/null', ...args], { cwd: folder, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
  const commit = (name, stretch) => { put(name, stretch); git('add', 'stretches'); git('commit', '-qm', name); };
  git('init', '-qb', 'main');
  commit('00100000', { from: '00100000', to: '001000FF', ...SONY });
  git('switch', '-qc', 'one');
  commit('001F1558', { from: '001F1558', to: '001F15EF', ...SONY });
  git('switch', '-qc', 'two', 'main');
  commit('001EFF90', { from: '001EFF90', to: '001F1653', ...SONY });
  git('merge', '-q', '--no-edit', 'one');
  assert.equal(ps2(withStretches(GAME, folder, WHERE), WHERE).stretches.length, 3);
}));

test('The Sims\' parts are each in a file, and none in original.json', () => {
  const folder = fileURLToPath(new URL('../../games/the-sims/proof/', import.meta.url));
  const original = JSON.parse(readFileSync(join(folder, 'original.json'), 'utf8'));
  assert.equal(original.compiler.stretches, undefined);
  assert.equal(ps2(withStretches(original, folder, WHERE), WHERE).stretches.length, stretchFiles(folder).length);
});

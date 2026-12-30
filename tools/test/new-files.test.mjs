// The name of a file of C a branch adds (../lib/new-files.mjs, #2890): which need a function's address in it, and what
// main has, on a made-up version and a made-up repository.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { cutByCalls, filesOnMain, newWithoutAddress } from '../lib/new-files.mjs';

const state = (key, file) => ({ key, twin: file && { name: `Twin_${key}`, file, line: 1 } });

test('a new file of C with twins needs the address of one of them in its name, and is given one', () => {
  const states = [state('002ED450', 'src/packets.c'), state('002ED4A0', 'src/packets.c'), state('002ED500', null)];
  assert.deepEqual(newWithoutAddress(states, new Set()), [{ file: 'src/packets.c', name: 'src/packets-002ED450.c' }]);
  for (const name of ['src/packets-002ED450.c', 'src/packets-002ed4a0.c', 'src/002ED450.c']) {
    assert.deepEqual(newWithoutAddress(states.map(each => state(each.key, each.twin && name)), new Set()), [], name);
  }
  // another function's address says nothing of this file
  assert.equal(newWithoutAddress([state('002ED450', 'src/packets-002ED500.c')], new Set()).length, 1);
  // nor does a folder's name
  assert.equal(newWithoutAddress([state('002ED450', 'src/002ED450/packets.c')], new Set()).length, 1);
});

test('a file main has keeps its name, and so does a shared library\'s', () => {
  assert.deepEqual(newWithoutAddress([state('002ED450', 'src/packets.c')], new Set(['src/packets.c'])), []);
  assert.deepEqual(newWithoutAddress([state('002ED450', 'kit/ps2/lib/text/text.c')], new Set()), []);
});

test('a function of another program of the disc goes by its address alone', () => {
  assert.deepEqual(newWithoutAddress([state('00100000@SOUND.IRX', 'src/sound.c')], new Set()), [{ file: 'src/sound.c', name: 'src/sound-00100000.c' }]);
  assert.deepEqual(newWithoutAddress([state('00100000@SOUND.IRX', 'src/sound-00100000.c')], new Set()), []);
});

test('only a version whose tasks are cut by calls is asked for it', () => {
  assert.equal(cutByCalls([{ name: 'Functions 08000200 to 08000380' }, { name: 'The walk', part: true }]), false);
  assert.equal(cutByCalls([{ name: 'The walk', part: true }, { name: 'Functions 002ED450 to 002ED500', calls: true }]), true);
});

test('the files main has are the version\'s of C, wherever they are in it, and none are known with no main', () => {
  const cwd = mkdtempSync(join(tmpdir(), 'dp-new-files-'));
  const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
  const put = path => { mkdirSync(dirname(join(cwd, path)), { recursive: true }); writeFileSync(join(cwd, path), `// ${path}\n`); };
  try {
    git('init', '-q', '-b', 'main');
    for (const [name, value] of [['user.name', 'Test'], ['user.email', '1+test@users.noreply.github.com'], ['core.autocrlf', 'false'], ['core.hooksPath', '.git/hooks'], ['commit.gpgsign', 'false']]) git('config', name, value);
    for (const path of ['games/made-up/c/main.c', 'games/made-up/c/src/ball.c', 'games/made-up/c/src/ball.h', 'games/other/c/src/walk.c']) put(path);
    git('add', '.');
    git('commit', '-qm', 'main');
    const base = git('rev-parse', 'HEAD');
    put('games/made-up/c/src/late.c');
    assert.deepEqual([...filesOnMain('made-up/c', base, cwd)].sort(), ['main.c', 'src/ball.c']);
    assert.equal(filesOnMain('made-up/c', null, cwd), null);
  } finally {
    rmSync(cwd, { recursive: true, force: true });
  }
});

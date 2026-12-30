// Launcher SHA-1 tests across plain C and the processor's own instructions.
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { cc, compileShared, runCompile } from './launcher-shared.mjs';

// a clang older than 16 keeps to plain C on Linux on ARM (launcher/sha1_arm.h)
function isOldClang() {
  const version = /clang version (\d+)/.exec(spawnSync(cc, ['--version'], { encoding: 'utf8' }).stdout ?? '');
  return version !== null && Number(version[1]) < 16;
}

function expectedWay() {
  if (process.platform === 'darwin' && process.arch === 'arm64') return 'arm';
  if (process.platform !== 'linux') return undefined;
  let text;
  try {
    text = readFileSync('/proc/cpuinfo', 'utf8');
  } catch {
    return undefined;
  }
  const features = new Set();
  for (const line of text.split('\n')) {
    const match = /^(?:flags|Features)\s*:\s*(.*)$/.exec(line);
    if (!match) continue;
    for (const word of match[1].trim().split(/\s+/)) if (word) features.add(word);
  }
  if (features.has('sha_ni') && features.has('ssse3') && features.has('sse4_1')) return 'x86';
  if (features.has('sha1') && !isOldClang()) return 'arm';
  return undefined;
}

test('launcher SHA-1 matches FIPS vectors, split updates, alignments, and file hashing', () => {
  const work = join(LOCAL, 'tmp', `launcher-sha1-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const srcs = [join(LAUNCHER_DIR, 'test_sha1.c'), join(LAUNCHER_DIR, 'disc_hash.c')];
    const bin = join(work, process.platform === 'win32' ? 'test_sha1.exe' : 'test_sha1');
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR,
      '-o', bin,
      ...srcs,
    ]);

    const args = [];
    const way = expectedWay();
    if (way) args.push(way);
    for (const size of [8 * 1024 * 1024, 8 * 1024 * 1024 - 13]) {
      const bytes = randomBytes(size);
      const path = join(work, `bytes-${size}.bin`);
      writeFileSync(path, bytes);
      args.push(path, createHash('sha1').update(bytes).digest('hex'));
    }

    const res = spawnSync(bin, args, { encoding: 'utf8' });
    assert.equal(res.status, 0, `${bin} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('test_sha1 ok'), res.stdout);

    if (process.platform !== 'win32' && spawnSync('clang', ['--version'], { encoding: 'utf8' }).status === 0) {
      const sanBin = join(work, 'test_sha1_san');
      const sanBuild = compileShared('clang', [
        '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
        '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
        '-I', LAUNCHER_DIR,
        '-o', sanBin,
        ...srcs,
      ]);
      assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
      const sanRun = spawnSync(sanBin, args, { encoding: 'utf8' });
      assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
      assert.ok(sanRun.stdout.includes('test_sha1 ok'), sanRun.stdout);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

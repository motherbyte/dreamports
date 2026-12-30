// The NES kit in C against stored hashes from the kit before its PSP speed changes: 2,000 frames of seeded random
// register writes, mirrorings, sprites, clipping, greyscale, mid-line changes and sound, on the normal double path
// and on the PSP's integer double path (DP_APU_FAST_DOUBLE).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { COMPUTER_FLAGS, cKit } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';

const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
const OLD_DIGEST = 'a71766fa8d57b3e7e8761fb786b148f8b29c44d1c389871a0ab64d3979ae0689';

test('NES kit random writes match the stored old-kit hashes on normal and PSP integer double paths', () => {
  const work = join(LOCAL, 'tmp', `kit-nes-same-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const nes = cKit('nes');
    const sources = [
      join(REPO, 'tools', 'test', 'kit-nes-same.c'),
      ...nes.sources.filter(f => !f.endsWith('libc.c')),
    ];
    for (const fast of [false, true]) {
      const bin = join(work, process.platform === 'win32' ? `kit-nes-same-${fast}.exe` : `kit-nes-same-${fast}`);
      const build = spawnSync(cc, [
        '-std=c11', '-O2', '-fwrapv', ...COMPUTER_FLAGS, '-w',
        ...(fast ? ['-DDP_APU_FAST_DOUBLE'] : []),
        ...nes.folders.flatMap(f => ['-I', f]),
        ...sources, '-o', bin, '-lm',
      ], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(build.status, 0, `${cc} failed:\n${build.stderr}`);
      const run = spawnSync(bin, ['2000', '0x2934'], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(run.status, 0, `${bin} failed:\n${run.stderr}`);
      // Windows ends a line of text with \r\n, which the stored digest doesn't have.
      const digest = createHash('sha256').update(run.stdout.replaceAll('\r\n', '\n')).digest('hex');
      assert.equal(digest, OLD_DIGEST, `${fast ? 'PSP integer' : 'normal'} double path differs from the old NES kit`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

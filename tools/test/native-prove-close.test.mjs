// A computer build that ends before prove asks it to quit: closing it is no error, and playing on is one that says so.
import assert from 'node:assert/strict';
import { chmodSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { setTimeout as wait } from 'node:timers/promises';
import { openNativeRunner } from '../lib/native-prove.mjs';
import { LOCAL } from '../lib/paths.mjs';

const machine = { screen: [240, 160], sound: 32768, frame: [16777216, 280896], buttons: ['A'] };

test('a computer build that has ended can be closed, and says it ended when played on', { skip: process.platform === 'win32' }, async () => {
  const work = join(LOCAL, 'tmp', `native-prove-close-${process.pid}`);
  mkdirSync(work, { recursive: true });
  const program = join(work, 'ends.sh');
  try {
    // it says it's ready, with no lists, no state and no save, closes its input and ends a moment later
    writeFileSync(program, "#!/bin/sh\nexec 0<&-\nprintf 'R\\000\\000\\000\\000\\000\\000\\000'\nsleep 0.5\n");
    chmodSync(program, 0o755);
    const closed = await openNativeRunner({ program, copy: 'none', start: '', machine });
    await wait(50);
    await closed.close();
    const played = await openNativeRunner({ program, copy: 'none', start: '', machine });
    await wait(50);
    await assert.rejects(played.run(0, [[], []], []), /ended unexpectedly|closed its input/);
    await played.close();
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

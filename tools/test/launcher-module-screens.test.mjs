// Launcher full-size 1280x760 reference screen look tests.
import assert from 'node:assert/strict';
import { rmSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LOOK_HEIGHT, LOOK_PIXEL_SLACK, LOOK_WIDTH, SCREENS, checkLook, compare } from '../../launcher/look.mjs';
import { sdl3Flags } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { builtLauncher } from './launcher-shared.mjs';

test('the launcher draws its full-size screens with no window, and each matches its reference picture', async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', 'launcher-look-test');
  // a screen that differs stays in `work` beside a picture of where, which the launcher's workflow keeps
  let differs = true;
  try {
    // every screen drawn as a window of 1280 by 760 shows it, held to launcher/look/<screen>.png
    const results = await checkLook({ work, launcher: builtLauncher() });
    assert.equal(results.length, SCREENS.length);
    differs = results.some(result => !result.same);
    assert.deepEqual(results.filter(result => !result.same), [], 'a screen differs: node launcher/look.mjs says which, and --write keeps a change that is meant');

    // a picture is found different by a moved edge, and not by a blend's last bit
    const kept = { width: LOOK_WIDTH, height: LOOK_HEIGHT, rgba: new Uint8Array(LOOK_WIDTH * LOOK_HEIGHT * 4).fill(200) };
    const lastBit = { ...kept, rgba: kept.rgba.map(v => v + 1) };
    assert.equal(compare(lastBit, kept).same, true);
    assert.equal(compare(lastBit, kept).different, 0);
    const moved = { ...kept, rgba: Uint8Array.from(kept.rgba) };
    for (let y = 100; y < 110; y++) for (let x = 100; x < 100 + LOOK_PIXEL_SLACK; x++) moved.rgba[(y * LOOK_WIDTH + x) * 4] = 20;
    assert.equal(compare(moved, kept).same, false);
    assert.equal(compare(moved, kept).different, 10 * LOOK_PIXEL_SLACK);
    assert.equal(compare({ width: 640, height: 400, rgba: new Uint8Array(640 * 400 * 4) }, kept).same, false);
  } finally {
    if (!differs) rmSync(work, { recursive: true, force: true });
  }
});

test("the graphics card's list draws the same screens, held to the same pictures", async () => {
  if (!sdl3Flags()) return;
  const work = join(LOCAL, 'tmp', 'launcher-look-card-test');
  let differs = true;
  try {
    const results = await checkLook({ work, launcher: builtLauncher(), card: true });
    assert.equal(results.length, SCREENS.length);
    differs = results.some(result => !result.same);
    assert.deepEqual(results.filter(result => !result.same), [], 'a screen drawn by the list differs: node launcher/look.mjs --card says which, and the pictures show where');
  } finally {
    if (!differs) rmSync(work, { recursive: true, force: true });
  }
});

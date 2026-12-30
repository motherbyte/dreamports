// Guards behavioral parity between the native C launcher (--ui-script / --trace-ui) and the website launcher
// (dist/ in headless Chrome at 1280x760) using one shared list of key, controller, mouse, and text presses, whatever
// games games/ holds.
import assert from 'node:assert/strict';
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { after, describe, test } from 'node:test';
import { GAMES, STEPS, buildRepoStubModules, checkParity, runNativeTrace } from '../../launcher/parity.mjs';
import { buildLauncher, sdl3Flags } from '../lib/c.mjs';
import { findChrome } from '../lib/chrome.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';

const work = join(LOCAL, 'tmp', `launcher-parity-test-${process.pid}`);
const DIST = join(REPO, 'dist');

after(() => rmSync(work, { recursive: true, force: true }));

const hasChrome = () => {
  try {
    findChrome();
    return true;
  } catch {
    return false;
  }
};
// with no website built, or no browser to open it in, the native launcher plays the presses alone: on GitHub's
// machines, which have a browser, a missing one is an error
const withWebsite = existsSync(join(DIST, 'index.html')) && (Boolean(process.env.CI) || hasChrome());

let program;
const launcher = () => {
  mkdirSync(work, { recursive: true });
  return program ??= buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
};

/** The native launcher's state after every press, each the same as the website's when there's one to compare with. */
async function statesOf(name, { gamesDir = join(REPO, 'games'), distDir = DIST } = {}) {
  const own = join(work, name);
  mkdirSync(own, { recursive: true });
  if (!withWebsite) return runNativeTrace(launcher(), buildRepoStubModules(own, gamesDir), own, STEPS, gamesDir);
  const { diffs, nativeStates } = await checkParity({ launcher: launcher(), work: own, gamesDir, distDir });
  assert.equal(diffs.length, 0, diffs.slice(0, 10).map(d =>
    `step ${d.step} (${d.label}) .${d.field}: native=${JSON.stringify(d.native)} web=${JSON.stringify(d.web)}`
  ).join('\n'));
  return nativeStates;
}

function visitsEveryScreen(states) {
  assert.equal(states.length, STEPS.length + 1);
  const screens = new Set(states.map(s => s.screen));
  for (const scr of ['catalog', 'settings', 'inspect', 'achievements', 'make', 'about', 'profile']) {
    assert.ok(screens.has(scr), `trace must visit screen ${scr}`);
  }
  assert.ok(states.some(s => s.screen === 'inspect' && s.extraIndex === 1), 'trace switches Extras on Inspect');
  assert.ok(states.some(s => s.screen === 'make' && s.othersOpen === true), 'trace toggles Other languages on Make');
}

// Two games games/ doesn't have, each first in its row: one for a console with games already, and one for a console
// with none and never any, whose place among the systems comes first too.
const MADE_UP = [
  { id: 'a-made-up-game', title: 'A Made-up Game', console: 'gba', platform: 'Game Boy Advance' },
  { id: 'another-made-up-game', title: 'Another Made-up Game', console: 'a-made-up-console', platform: 'A Made-up Console' },
];

/** A games/ with the games compared and the made-up ones. */
function gamesWithMore() {
  const folder = join(work, 'games');
  mkdirSync(folder, { recursive: true });
  for (const id of GAMES) symlinkSync(join(REPO, 'games', id), join(folder, id), 'junction');
  for (const { id, title, platform } of MADE_UP) {
    mkdirSync(join(folder, id));
    writeFileSync(join(folder, id, 'entry.md'), `---\ntitle: ${title} Dreamport\nplatform: ${platform}\n---\n`);
  }
  return folder;
}

/** The built website with the made-up games in its rows, each a copy of a real one's place there. */
function websiteWithMore() {
  const folder = join(work, 'site'), page = join(folder, 'index.html');
  // the games' own files and recordings, most of the site, aren't what's compared
  const left = [join(DIST, 'play'), join(DIST, 'media')];
  cpSync(DIST, folder, { recursive: true, filter: from => !left.includes(from) });
  const place = what => new RegExp(`<a class="slot"[^>]* data-${what}"[^]*?</a>`, 'g');
  let rows = 0;
  const html = readFileSync(page, 'utf8')
    .replace(place('game="crash-bandicoot-purple-dreamport'), slot => {
      rows++;
      return MADE_UP.map(({ id, title, console }) => slot
        .replaceAll('crash-bandicoot-purple', id)
        .replaceAll("Crash Bandicoot Purple: Ripto's Rampage", title)
        .replace('data-of="gba"', `data-of="${console}"`)).join('') + slot;
    })
    .replace(place('system="gba'), slot => slot
      .replace('#gba', '#a-made-up-console')
      .replace('data-system="gba"', 'data-system="a-made-up-console"')
      .replaceAll('Game Boy Advance', 'A Made-up Console') + slot);
  assert.equal(rows, 3, 'the row on the page and the two rows it can show each have the made-up games');
  for (const { id, console } of MADE_UP) {
    assert.equal(html.split(`data-game="${id}-dreamport" data-of="${console}"`).length - 1, rows, `${id} is in every row`);
  }
  assert.equal(html.split('data-system="a-made-up-console"').length - 1, rows, 'the console with no game before is in every row');
  writeFileSync(page, html);
  return folder;
}

test('shared parity press sequence covers key, controller, mouse, and text inputs', () => {
  const kinds = new Set(STEPS.map(s => s.kind));
  for (const kind of ['key', 'pad', 'mouse', 'text']) {
    assert.ok(kinds.has(kind), `STEPS must include ${kind} inputs`);
  }
  assert.ok(STEPS.length >= 60, `expected comprehensive press sequence, got ${STEPS.length}`);
});

describe('native launcher and website launcher', { concurrency: true, skip: !sdl3Flags() && 'SDL3 is not on this computer' }, () => {
  let played;
  const today = () => played ??= statesOf('today');

  test('behave identically across every press step', async () => {
    visitsEveryScreen(await today());
  });

  test('behave the same with more games in games/, on a console that has some and on one that has none', async () => {
    const more = await statesOf('more', { gamesDir: gamesWithMore(), distDir: withWebsite ? websiteWithMore() : DIST });
    visitsEveryScreen(more);
    assert.deepEqual(more, await today());
  });
});

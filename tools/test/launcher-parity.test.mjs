// Holds the launcher on the site to the launcher on a computer: the same presses leave both in the same state, and the same
// screens come out as the same picture (launcher/parity.mjs), whatever games games/ holds.
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { after, describe, test } from 'node:test';
import { GAMES, STEPS, buildRepoStubModules, checkParity, runNativeTrace } from '../../launcher/parity.mjs';
import { buildLauncher, sdl3Flags } from '../lib/c.mjs';
import { findChrome, go, openChrome } from '../lib/chrome.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { serveRepository } from '../lib/server.mjs';

const work = join(LOCAL, 'tmp', `launcher-parity-test-${process.pid}`);

after(() => rmSync(work, { recursive: true, force: true }));

const hasChrome = () => {
  try {
    findChrome();
    return true;
  } catch {
    return false;
  }
};
// with no browser to open the site's in, the computer's plays the presses alone: on GitHub's machines, which have a
// browser, a missing one is an error
const withSite = Boolean(process.env.CI) || hasChrome();

let program;
const launcher = () => {
  mkdirSync(work, { recursive: true });
  return program ??= buildLauncher(join(work, process.platform === 'win32' ? 'dreamports-launcher.exe' : 'dreamports-launcher'));
};

/** The computer's launcher's state after every press. */
function statesOf(name, gamesDir = join(REPO, 'games')) {
  const own = join(work, name);
  mkdirSync(own, { recursive: true });
  return runNativeTrace(launcher(), buildRepoStubModules(own, gamesDir), own, STEPS, gamesDir);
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

test('shared parity press sequence covers key, controller, mouse, and text inputs', () => {
  const kinds = new Set(STEPS.map(s => s.kind));
  for (const kind of ['key', 'pad', 'mouse', 'text']) {
    assert.ok(kinds.has(kind), `STEPS must include ${kind} inputs`);
  }
  assert.ok(STEPS.length >= 60, `expected comprehensive press sequence, got ${STEPS.length}`);
});

describe('the launcher on a computer and on the site', { skip: !sdl3Flags() && 'SDL3 is not on this computer' }, () => {
  test('are the same after every press, and draw the same screens', { skip: !withSite && 'There is no Chrome on this computer' }, async () => {
    const { diffs, pictures, nativeStates } = await checkParity({ launcher: launcher(), work: join(work, 'both') });
    assert.equal(diffs.length, 0, diffs.slice(0, 10).map(d =>
      `step ${d.step} (${d.label}) .${d.field}: computer=${JSON.stringify(d.native)} site=${JSON.stringify(d.web)}`).join('\n'));
    assert.deepEqual(pictures, []);
    visitsEveryScreen(nativeStates);
  });

  test('behave the same with more games in games/, on a console that has some and on one that has none', () => {
    const today = statesOf('today');
    visitsEveryScreen(today);
    assert.deepEqual(statesOf('more', gamesWithMore()), today);
  });
});

test('the built site opens the launcher at its address, and its address follows it', { skip: !existsSync(join(REPO, 'dist/launcher/launcher.wasm')) ? 'The site is not built' : !withSite && 'There is no Chrome on this computer' }, async () => {
  const rules = /Content-Security-Policy: (default-src.*)/.exec(readFileSync(join(REPO, 'public/_headers'), 'utf8'))[1];
  const server = await serveRepository({
    root: join(REPO, 'dist'),
    async answer(_request, response, path) {
      response.setHeader('content-security-policy', rules);
      if (!path.startsWith('/api/')) return false;
      response.writeHead(200, { 'content-type': 'application/json' });
      response.end('{}');
      return true;
    },
  });
  const page = await openChrome({ profile: join(work, 'site-chrome'), headless: true, fresh: true, webgl: true });
  const until = async (what, says) => {
    const end = Date.now() + 30_000;
    while (!await page.evaluate(what).catch(() => false)) {
      assert.ok(Date.now() < end, `${says}: it is at ${await page.evaluate('location.pathname')}`);
      await new Promise(done => setTimeout(done, 100));
    }
  };
  const shown = "document.documentElement.classList.contains('is-shown')";
  try {
    // a game's own page from before goes to its page in the launcher
    await go(page, `${server.url}/play/sonic-advance/`);
    await until(`${shown} && location.pathname === '/dreamports/sonic-advance-dreamport/'`, 'the launcher shows at the game\'s page');
    // the launcher takes keys once the page has come in, a moment later: pressed again each second until then
    const escape = async () => {
      for (const type of ['keyDown', 'keyUp']) await page.send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 });
    };
    const again = setInterval(() => void escape().catch(() => {}), 1000);
    try {
      await until("location.pathname !== '/dreamports/sonic-advance-dreamport/'", 'the address follows the launcher back to the row');
    } finally {
      clearInterval(again);
    }
  } finally {
    await page.close();
    await server.close();
  }
});

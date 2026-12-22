// Opens a Dreamport's page in the browser with the contributor's copy, as a player would: the kit's start screen
// takes the copy, and Play starts the game. With ?proof in the address, the kit's proof mode then waits for a tool
// to run each frame (kit/gba/proof.js). A version whose code is in C is built to WebAssembly first, so the page runs
// the C as it is now, on its console's kit in C (kit/c/README.md).

import { existsSync, mkdirSync, readFileSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { go, until, giveFile } from './chrome.mjs';
import { LOCAL, gameFolder } from './paths.mjs';
import { otherVersions } from './proof-files.mjs';
import { copyFiles } from './read-copy.mjs';

/** Whether `game`'s or version's src/ has any C source files. */
export function hasC(game) {
  const src = join(gameFolder(game), 'src');
  return existsSync(src) && readdirSync(src).some(name => name.endsWith('.c'));
}

/** Builds the game's or version's C, if its src/ has any, to src/game.wasm. */
export async function buildIfC(game) {
  if (!hasC(game)) return;
  const { buildGame } = await import('./c.mjs');
  await buildGame(gameFolder(game));
}

/** Builds the game's or version's C for a quick round of prove, with no pass over it for its waits, and returns the
 *  module, which openQuickly's page plays, or null for a game that has to be played on its own page (c.mjs). */
export async function buildQuickly(game) {
  if (!hasC(game)) return null;
  const { buildGame, buildsQuickly } = await import('./c.mjs');
  if (!buildsQuickly(gameFolder(game))) return null;
  const out = join(LOCAL, 'c', 'quick', ...game.split('/'), 'game.wasm');
  mkdirSync(dirname(out), { recursive: true });
  return buildGame(gameFolder(game), out, { quick: true });
}

/** Whether this browser can put WebAssembly that waits away by itself, as openQuickly's page has it do. */
export const canPlayQuickly = page => page.evaluate(`typeof WebAssembly.Suspending === 'function' && typeof WebAssembly.promising === 'function'`);

// the code of the game's own page
function pageOf(game) {
  const page = join(gameFolder(game), 'src', 'main.js');
  return existsSync(page) ? readFileSync(page, 'utf8') : '';
}

/** Whether the game's page tells it what each frame's V-blank finds held (kit/gba/input.js nextGbaKeys). */
export const givesNextKeys = game => pageOf(game).includes('nextGbaKeys');

/** Whether openQuickly's page can play a recording as the game's own page does: one console's, that starts with nothing
 *  saved, from a start point of which the page itself reads nothing, on a page that tells the proof tools nothing. */
export function playsQuickly(game, recording) {
  const page = pageOf(game), start = new URLSearchParams(recording.start ?? '');
  const reads = [...page.matchAll(/\.(?:has|get|getAll)\(\s*['"]([^'"]+)['"]/g)].map(([, word]) => word);
  return !recording.players && !Object.keys(recording.saves ?? {}).length && !/\bdreamportsProof\??\.\w+\s*=[^=]/.test(page) && !reads.some(word => start.has(word));
}

/** Opens the tools' own page for a quick round (quick-page.js) on a game `server` holds as buildQuickly made it, with the
 *  copy beside it (serveQuickly), and waits for the game. */
export async function openQuickly(page, server, game, { query = '' } = {}) {
  await go(page, `${server.url}/tools/lib/quick-page.html${query}`);
  await page.evaluate(`startQuick(${JSON.stringify({ next: givesNextKeys(game) })})`);
}

/** Has `server` hold what openQuickly's page asks it for. */
export function serveQuickly(server, module, copy) {
  server.serve('/proof/game.wasm', readFileSync(module));
  server.serve('/proof/copy', readFileSync(copy));
}

/** Builds the game's or version's C for this computer via buildGameNative and returns the program path. */
export async function buildForComputer(game) {
  if (!hasC(game)) {
    const others = otherVersions(game);
    throw new Error(others.length
      ? `${game} is in JavaScript, and --computer needs a version in C: try ${others.map(v => `${v} --computer`).join(' or ')}.`
      : `games/${game}/src/ has no C for --computer to build.`);
  }
  const { buildGameNative } = await import('./c.mjs');
  const out = join(LOCAL, 'c', 'native', ...game.split('/'), process.platform === 'win32' ? 'game.exe' : 'game');
  mkdirSync(dirname(out), { recursive: true });
  return buildGameNative(gameFolder(game), out);
}

/** Loads games/<game>/ with `query`, gives it the copy and, when `start`, presses Play and waits for the game. `game`
 *  can be a version in another language, such as sonic-battle/c (src/lib/languages.mjs). `saves`, each key's bytes, are
 *  the saves the game starts from under the proof tools, as a player's report carries them (kit/gba/save.js). `built`
 *  says the caller built the C already, as prove does once before its recordings play at the same time: two builds at
 *  once write the same files. */
export async function openDreamport(page, server, game, copy, { query = '', start = true, saves = null, built = false } = {}) {
  if (!existsSync(join(gameFolder(game), 'index.html'))) {
    // a game that started in C has no JavaScript version, and the tools name its version in C (src/lib/languages.mjs)
    const others = otherVersions(game);
    throw new Error(others.length ? `${game} has no version in JavaScript, as it started in C: the tools name it ${others[0]}, as in npm run dp -- prove ${others[0]}.`
      : `games/${game}/ has no index.html, the page the game starts from.`);
  }
  if (!built) await buildIfC(game);
  if (saves) {
    // there before any of the page's code runs, as a game may open its save as it loads
    const given = Object.fromEntries(Object.entries(saves).map(([key, bytes]) => [key, Buffer.from(bytes).toString('base64')]));
    await page.send('Page.addScriptToEvaluateOnNewDocument', { source: `globalThis.dreamportsProofSaves = ${JSON.stringify(given)};` });
  }
  await go(page, `${server.url}/games/${game}/${query}`);
  await until(page, `document.querySelector('.setup')?.dataset.restored === 'true' && !!document.querySelector('.rom input[type=file]')`, 'the game\'s start screen, where it takes the copy');
  // what it says about this copy: a page that kept one from last time has read that by now, and has Play ready before it starts reading this
  await page.evaluate(`window.__copyRead = false; new MutationObserver(records => { if (records.some(r => r.target.matches('.rom') && r.target.dataset.state !== 'reading')) window.__copyRead = true; }).observe(document, { subtree: true, attributes: true, attributeFilter: ['data-state'] })`);
  // nothing is kept with the proof modes, as the game starts from power-on with nothing saved
  if (query.includes('proof')) await page.evaluate(`{ const keep = document.querySelector('.remember input'); if (keep) keep.checked = false; }`);
  // a .cue with the tracks it names, as a player chooses them together
  await giveFile(page, '.rom input[type=file]', await copyFiles(copy));
  const wrong = `document.querySelector('[data-kind="error"]')?.textContent.trim()`;
  await until(page, `window.__copyRead || !!${wrong}`, 'the game to read the copy');
  const refused = await page.evaluate(wrong);
  if (refused) throw new Error(`The game didn't take the copy: ${refused}`);
  await until(page, `!document.querySelector('.play').disabled`, 'Play to be ready', 5000);
  if (!start) return;
  if (!(await page.evaluate(`typeof dreamportsProof === 'object'`)) && query.includes('proof')) {
    throw new Error(`games/${game}/ has no proof mode: its page calls proof?.watch(screen, input) from the kit (kit/gba/README.md).`);
  }
  await page.evaluate(`document.querySelector('.play').click()`);
  if (query.includes('proof')) await page.evaluate(`Promise.race([dreamportsProof.ready, new Promise((_, reject) => setTimeout(() => reject(new Error('The game didn\\'t start.')), 60000))])`);
}

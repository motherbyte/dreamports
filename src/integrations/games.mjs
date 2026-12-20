// Puts the games in this repository on the site (#74), and the kits they start from (#76). After
// `astro build`, each folder in games/ is copied as it is to dist/play/<game>/, and each in kit/ to
// dist/kit/<console>/, which Cloudflare serves at /play/<game>/ and /kit/<console>/ as plain files, all but
// their notes, which are for the people making them (docs/NOTES.md). A game's version in C, games/<game>/c/, is built
// to WebAssembly as it's copied, to /play/<game>/c/src/game.wasm, on the kit in C of the console its proof/original.json
// names (kit/c/README.md). A game that started in C, with no JavaScript version, has no page of its own, so its address,
// /play/<game>/, gets one that sends players on to its version's, /play/<game>/c/. The build stops and names every problem if a folder breaks one of the rules in
// games/README.md, if a note breaks the rules for notes, or if the site grows past what Cloudflare's free plan takes.
import { copyFile, cp, lstat, mkdir, readdir, readFile, writeFile } from 'node:fs/promises';
import { availableParallelism } from 'node:os';
import { dirname, join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { ENTRY } from '../lib/entries.mjs';
import { LANGUAGES, OTHER_LANGUAGES, TRIALS } from '../lib/languages.mjs';
import { checkNotes } from '../lib/notes.mjs';
import { unsafeMarkdownIn } from '../lib/sanitize.mjs';

// a game's folder name is its address: lowercase letters and numbers, with single dashes between them
const NAME = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;
const LICENSES = ['LICENSE', 'LICENSE.md', 'LICENSE.txt', 'COPYING', 'COPYING.md', 'COPYING.txt'];
// what Cloudflare's free plan serves in one version of the site: this many files, none bigger than this
const MOST_FILES = 20_000;
const MOST_BYTES = 25 * 1024 * 1024;
// the two kinds of folders: games, each with a page of its own, and the kits they share, one for each console
const GAMES = { folder: 'games', address: 'play', what: 'game', example: 'sonic-advance', page: true };
const KITS = { folder: 'kit', address: 'kit', what: 'kit', example: 'gba', page: false };

/** @returns {import('astro').AstroIntegration} */
export default function games() {
  let root = '';
  return {
    name: 'dreamports-games',
    hooks: {
      'astro:config:done': ({ config }) => {
        root = fileURLToPath(config.root);
      },
      'astro:build:done': async ({ dir, logger }) => {
        const site = fileURLToPath(dir);
        const found = [];
        for (const kind of [GAMES, KITS]) {
          const folder = join(root, kind.folder);
          const names = await folders(folder);
          const problems = [];
          for (const name of names) problems.push(...(await problemsWith(kind, folder, name, site)));
          stopIf(`The ${kind.what}s in ${kind.folder}/ can’t go on the site`, problems);
          found.push({ kind, folder, names });
        }
        stopIf('These notes break the rules for notes (docs/NOTES.md)', checkNotes(root).map(({ path, why }) => `${path}: ${why}`));
        for (const { kind, folder, names } of found) {
          for (const name of names) await copy(join(folder, name), join(site, kind.address, name));
          logger.info(names.length ? `Copied to /${kind.address}/: ${names.join(', ')}` : `No ${kind.what}s in ${kind.folder}/`);
        }
        // each version in C, built from its source rather than from a game.wasm someone left in it
        const built = [];
        const C = LANGUAGES.c.folder;
        // Cloudflare's build starts with nothing the last one made, but for the folders its build cache keeps, of
        // which Astro's is one (node_modules/.astro). What the games' builds keep is carried there and back, so a
        // game nothing has changed in is taken as it was built, and the console's stack, which takes minutes to
        // read from nothing, is read again only for the files that changed (#2507).
        const carried = process.env.WORKERS_CI ? join(root, 'node_modules', '.astro', 'dreamports') : null;
        const CARRY = ['c/modules', 'c/objects', 'c/stack', 'gba/agbcc', 'gba/old_agbcc', 'gba/agbcc.json'];
        const carry = async (from, to) => {
          for (const each of CARRY) {
            if (!(await exists(join(from, each)))) continue;
            await mkdir(dirname(join(to, each)), { recursive: true });
            await cp(join(from, each), join(to, each), { recursive: true, force: true, preserveTimestamps: true });
          }
        };
        if (carried) await carry(carried, join(root, '.dreamports'));
        const readyGame = process.env.DP_READY_GAME || null;
        for (const name of found.find(({ kind }) => kind === GAMES).names) {
          const version = join(root, 'games', name, C);
          if (!(await exists(join(version, 'index.html')))) continue;
          const outWasm = join(site, 'play', name, C, 'src', 'game.wasm');
          if (readyGame && name !== readyGame) {
            const { copyWarmBuild } = await import('../../tools/lib/c.mjs');
            if (await copyWarmBuild(version, outWasm)) built.push(`${name}/${C}`);
            else logger.info(`Skipped cold sibling build during ready: ${name}/${C}`);
            continue;
          }
          const { buildGame } = await import('../../tools/lib/c.mjs');
          await buildGame(version, outWasm);
          built.push(`${name}/${C}`);
        }
        if (built.length) logger.info(`Built to WebAssembly: ${built.join(', ')}`);
        if (carried) await carry(join(root, '.dreamports'), carried);
        // a game with no JavaScript version plays at its own address all the same, in its version in another language
        const sent = [];
        for (const name of found.find(({ kind }) => kind === GAMES).names) {
          if (await exists(join(root, 'games', name, 'index.html'))) continue;
          const language = OTHER_LANGUAGES.find((key) => built.includes(`${name}/${LANGUAGES[key].folder}`));
          if (!language) continue;
          await writeFile(join(site, 'play', name, 'index.html'), sendOn(`${LANGUAGES[language].folder}/`));
          sent.push(`${name} to ${name}/${LANGUAGES[language].folder}`);
        }
        if (sent.length) logger.info(`Sent on: ${sent.join(', ')}`);
        // what every console's games read about their console (kit/consoles.js)
        await copyFile(join(root, 'kit', 'consoles.js'), join(site, 'kit', 'consoles.js'));

        const { files } = await walk(site, true);
        const largest = files.reduce((most, file) => Math.max(most, file.size), 0);
        stopIf('The site is too big for Cloudflare’s free plan', [
          ...(files.length > MOST_FILES ? [`It has ${count(files.length)} files, and the plan takes ${count(MOST_FILES)}.`] : []),
          ...files
            .filter((file) => file.size > MOST_BYTES)
            .map((file) => `${relative(site, file.path)} is ${mib(file.size)}, and the plan takes files up to ${mib(MOST_BYTES)}.`),
        ]);
        logger.info(
          `The site has ${count(files.length)} files, the largest ${mib(largest)}: Cloudflare’s free plan takes ${count(MOST_FILES)}, of up to ${mib(MOST_BYTES)} each`,
        );
      },
    },
  };
}

// every game's or kit's folder name: whatever is in games/ or kit/ besides plain files, such as its
// README, and names starting with a dot
async function folders(folder) {
  try {
    const entries = await readdir(folder, { withFileTypes: true });
    return entries.filter((entry) => !entry.isFile() && !entry.name.startsWith('.')).map((entry) => entry.name).sort();
  } catch (error) {
    if (error.code === 'ENOENT') return [];
    throw error;
  }
}

// what keeps games/<name>/ or kit/<name>/ off the site, in words for whoever made it: nothing, when it's ready
async function problemsWith(kind, folder, name, site) {
  const { what } = kind;
  const at = `${kind.folder}/${name}/`;
  const problems = [];
  if (!NAME.test(name)) {
    problems.push(`${at}: The folder’s name is the ${what}’s address, so it has only lowercase letters, numbers and single dashes, such as ${kind.example}.`);
  }
  if (!(await lstat(join(folder, name))).isDirectory()) {
    return [...problems, `${at}: A ${what} is a folder of its own, not a link to one somewhere else.`];
  }
  const { files, others } = await walk(join(folder, name), false);
  const paths = new Set(files.map((file) => relative(join(folder, name), file.path)));
  // a game that started in another language, as new games start in C, has its page in that language's folder alone
  const elsewhere = kind.page && OTHER_LANGUAGES.some((language) => paths.has(join(LANGUAGES[language].folder, 'index.html')));
  if (kind.page && !paths.has('index.html') && !elsewhere) problems.push(`${at}: It needs an index.html, the page the game starts from, or its version in C's, c/index.html.`);
  if (kind.page && !paths.has(ENTRY)) problems.push(`${at}: It needs its entry, ${ENTRY}, which says everything about it and makes its page on the site.`);
  else if (kind.page && paths.has(ENTRY)) {
    const entryText = await readFile(join(folder, name, ENTRY), 'utf8');
    for (const problem of unsafeMarkdownIn(entryText)) problems.push(`${at}${ENTRY}: ${problem}`);
  }
  // a version in another language is a page of its own, in the folder named after its language
  for (const language of kind.page ? OTHER_LANGUAGES : []) {
    const own = LANGUAGES[language].folder;
    if (![...paths].some((path) => path.startsWith(`${own}${sep}`))) continue;
    if (!paths.has(join(own, 'index.html'))) problems.push(`${at}${own}/: Its version in ${LANGUAGES[language].name} needs an index.html, the page it starts from.`);
    if (language === 'c' && ![...paths].some((path) => path.startsWith(join(own, 'src') + sep) && path.endsWith('.c'))) {
      problems.push(`${at}${own}/: Its version in C needs its C in src/, which the site builds to src/game.wasm.`);
    }
  }
  if (!LICENSES.some((license) => paths.has(license))) {
    problems.push(`${at}: It needs a license for its code, in a file named LICENSE or COPYING.`);
  }
  for (const other of others) {
    problems.push(`${at}${relative(join(folder, name), other)}: Every file has to be a plain file in the ${what}’s folder, not a link.`);
  }
  if (await exists(join(site, kind.address, name))) {
    problems.push(`${at}: The site already has its own /${kind.address}/${name}/, from public/ or src/pages/.`);
  }
  return problems;
}

// the page at a game's own address when it has no JavaScript version: it sends the player on to `to`, with what was after
// the address, such as ?proof, kept
const sendOn = (to) => `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex">
<title>Dreamports</title>
<script src="/send-on.js" data-to="${to}"></script>
<noscript><meta http-equiv="refresh" content="0; url=${to}"></noscript>
<style>html { background: #000; }</style>
</head>
<body><a href="${to}" style="color: #fff">Play</a></body>
</html>
`;

// the folders in a game's that stay off the site: its notes, and its trials, second versions only the tools know
// while they're tried (src/lib/languages.mjs)
const KEPT_OFF = new Set(['notes', ...Object.values(TRIALS).map((trial) => trial.folder)]);

// copies a game's or a kit's files in parallel batches, leaving out names starting with a dot, its notes and its trials
async function copy(from, to) {
  const items = (await walk(from, false)).files
    .map((file) => relative(from, file.path))
    .filter((rel) => !KEPT_OFF.has(rel.split(sep)[0]));
  const dirs = new Set(items.map((rel) => dirname(join(to, rel))));
  await Promise.all([...dirs].map((dir) => mkdir(dir, { recursive: true })));
  const CONCURRENCY = Math.max(4, Math.min(32, availableParallelism() * 4));
  let idx = 0;
  await Promise.all(Array.from({ length: Math.min(CONCURRENCY, items.length) }, async () => {
    while (idx < items.length) {
      const rel = items[idx++];
      await copyFile(join(from, rel), join(to, rel));
    }
  }));
}

// every file in a folder and the folders inside it, with its size, and anything else found there, such
// as a link; `hidden` says whether names starting with a dot count
async function walk(folder, hidden, found = { files: [], others: [] }) {
  for (const entry of await readdir(folder, { withFileTypes: true })) {
    if (!hidden && entry.name.startsWith('.')) continue;
    const path = join(folder, entry.name);
    if (entry.isDirectory()) await walk(path, hidden, found);
    else if (entry.isFile()) found.files.push({ path, size: (await lstat(path)).size });
    else found.others.push(path);
  }
  return found;
}

async function exists(path) {
  try {
    await lstat(path);
    return true;
  } catch (error) {
    if (error.code === 'ENOENT') return false;
    throw error;
  }
}

function stopIf(heading, problems) {
  if (problems.length) throw new Error(`${heading}:\n${problems.map((problem) => `- ${problem}`).join('\n')}`);
}

const count = (number) => number.toLocaleString('en');
const mib = (bytes) => `${Number((bytes / 1024 / 1024).toFixed(1))} MiB`;

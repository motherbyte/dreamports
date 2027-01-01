// A pull request's checks match what it changes (#2042). Every pull request ran every part of Check, and any file in
// tools/ started the consoles' own workflows on Linux, Mac and Windows, so a change to the status table's text started
// about forty checks, and a pull request for one game waited on every console's tests.
//
// This is the one place that says which files start which tests. PARTS lists Check's parts and the commands in each, and
// WORKFLOWS the consoles' own workflows. A command's files are worked out, never listed by hand: the files its test's
// script imports, and what those import, and each proof tool the test starts by its name, with what that imports. To those it adds what the scripts read without importing, which only a person can
// say: the folders a console owns (consolesOwning), what a file reads beside the code (BUILT and SERVED), and the few folders that
// are the site's or the docs' alone. A file nothing here knows starts everything.
//
// node .github/checks/checks.mjs is the second step of Check's first job, Stack. It asks GitHub which files the pull
// request changed and gives the parts to start, each with only the commands those files can reach, as the matrix of the
// jobs that follow. The light part, npm run check -- --exclude=launcher, is always among them, so the last job, Check,
// which main requires, reports on every pull request. The launcher part, npm run test:launcher, runs when a pull request
// changes what its tests read, build or start (#2846). If GitHub doesn't answer, or anything here fails, every part runs
// in full. The parts marked afterMerge are never among them: with --after-merge it gives those instead, plus parts marked
// onMain on every non-doc push to main, or every one of them on the week's run and a run by hand, as the matrix of After
// merge (#2447, #2846).
//
// node .github/checks/checks.mjs --write writes each console workflow's paths from the same answers, as GitHub decides
// from them alone whether a workflow starts, and the tests (test.mjs, which npm run check runs) fail when a workflow's
// paths aren't what this would write. --say <file>... prints what a change to those files would start.
//
// A console's workflow has two sets of paths (#2207). On main it starts on everything it reaches, shared code and all.
// On a pull request it starts only on the console's own files (ownOf), as no pull request waits for it, and one change
// to kit/c/ or tools/lib/ started all nine on three systems, 64 checks and up to 48 minutes of them, on every push.
// What a shared change breaks on a Mac or on Windows shows on main, right after the merge, and every week.
import { execFileSync } from 'node:child_process';
import { appendFileSync, readFileSync, writeFileSync } from 'node:fs';
import { posix } from 'node:path';
import { pathToFileURL } from 'node:url';
import { CONSOLES } from '../../kit/consoles.js';

// every console with tools of its own, all but the one that was never made
export const IDS = Object.keys(CONSOLES).filter(id => id !== 'made-up');

// Check's parts, side by side, each 15 minutes long unless it says, and the commands of each with the consoles they
// are of: the ones whose kit, tools or games they try. `site` marks what the site's own files start. `afterMerge`
// marks the slowest, from 10 to 31 minutes on #2444, which a pull request doesn't wait for: After merge runs them on
// main for what each push reaches, every week in full, and by hand, as the consoles' workflows already run there (#2447).
// `onMain` marks a part that runs in Check on matching pull requests and also in After merge on every push to main that
// changes anything but docs and in the week's full run (#2846).
export const PARTS = [
  // what every pull request runs: the types, the tools' own checks and every unit test outside the launcher's
  { part: 'light', commands: [{ run: 'npm run check -- --exclude=launcher', always: true }] },
  // the native launcher's unit tests, split out of the light part so changes that can't reach the launcher don't wait
  // for them, and run in After merge on every non-doc push to main and in the week's full run (#2846)
  { part: 'launcher', onMain: true, commands: [{ run: 'npm run test:launcher', launcher: true }] },
  // the site's build, and a new game's start in a real browser on each kind of console
  // 45 minutes, for the run with nothing kept: the build reads the console's stack for a game that keeps the console's
  // memory, which from nothing took 11 to 20 minutes on Sonic Advance in C, and under a second with the game kept (#2507)
  { part: 'site', minutes: 45, commands: [{ run: 'npm run build', site: true }, { run: 'npm run test:game', of: IDS }, { run: 'npm run test:capture-window', of: [] }] },
  // each function of a game kept as proven by the same bytes, built again and compared with the mark kept of the
  // original's, with nobody's copy. `proofs` marks it as started by the games of its consoles, which no other test reads (#2751)
  { part: 'proofs', commands: [{ run: 'npm run test:rebuilt-proofs', of: ['gba'], proofs: true }] },
  // the Nintendo 64's kit, proven against Parallel N64, which this job builds
  { part: 'n64 kit', commands: [{ run: 'npm run test:n64-kit', of: ['n64'] }] },
  // the kits and the consoles' emulators, and the Nintendo 64's function check, here as the functions job is near
  // its time. 25 minutes, as test:c-kit also plays each kit's program for a computer (#2204), and the part took all
  // of its 15, passing in 14 minutes 45 seconds and cut off in test:n64-twin, its last command (#2246)
  {
    part: 'consoles',
    minutes: 25,
    afterMerge: true,
    commands: [
      { run: 'npm run test:c-kit', of: ['gba', 'gb', 'gbc', 'nes'] },
      { run: 'npm run test:consoles', of: [] },
      { run: 'npm run test:real-console', of: ['nes'] },
      { run: 'npm run test:ps1-memories', of: ['ps1'] },
      { run: 'npm run test:n64-twin', of: ['n64'] },
    ],
  },
  // the Super Nintendo: its processor running one function at a time, its emulator saying what ran for the code
  // map, its function check, and the first half of its kit's programs, proven against Snes9x
  {
    part: 'snes',
    commands: [
      { run: 'npm run test:snes-call', of: ['snes'] },
      { run: 'npm run test:real-snes', of: ['snes'] },
      { run: 'npm run test:snes-twin', of: ['snes'] },
      { run: 'npm run test:snes-kit -- --half 1', of: ['snes'] },
    ],
  },
  // the second half of the Super Nintendo kit's programs, beside the first (#1641)
  { part: 'snes kit', afterMerge: true, commands: [{ run: 'npm run test:snes-kit -- --half 2', of: ['snes'] }] },
  // the function check, with a small program of the project's own built into a made-up cartridge, which mGBA
  // runs; match and the NES's function check; the whole cartridge rebuilt and every byte of it accounted for,
  // with another program of the project's own laid out as a linker lays it; and test:same-memory, which builds a
  // program of the project's own as a cartridge and as a Dreamport from the same C, and has prove find every
  // frame and the whole work memory the same in mGBA and in a browser (tools/README.md); and an NES library of
  // the project's own, found in a second made-up program by its short hash and proven there; and the GBA kit's
  // clock, measured against mGBA an instruction at a time on a made-up program's power-on; and the console's
  // stack in a Dreamport, which has to leave the same words as mGBA where a later function reads them unset, and
  // has to read the BIOS's addresses as mGBA's code does; the kit's loads where the console has no memory, which
  // have to give what mGBA's bus gives; and the kit as the sound hardware of a game that runs the sound engine itself
  {
    part: 'functions',
    commands: [
      { run: 'npm run test:twin', of: ['gba'] },
      { run: 'npm run test:clock', of: ['gba'] },
      { run: 'npm run test:stack', of: ['gba'] },
      { run: 'npm run test:bios-bus', of: ['gba'] },
      { run: 'npm run test:empty-bus', of: ['gba'] },
      { run: 'npm run test:sound-console', of: ['gba'] },
      { run: 'npm run test:match', of: ['gba'] },
      { run: 'npm run test:rebuild', of: ['gba'] },
      { run: 'npm run test:nes-twin', of: ['nes'] },
      { run: 'npm run test:n64-call', of: ['n64'] },
      { run: 'npm run test:same-memory', of: ['gba'] },
      { run: 'npm run test:nes-libraries', of: ['nes'] },
    ],
  },
  // the PlayStation's function check, its compiler and match, and a PlayStation library of the project's own,
  // found in a second program by building it with GCC 2.7.2 and by its short hash; they took half of the part
  // above when they ran in it, close to the 15-minute limit (#1742)
  {
    part: 'ps1',
    commands: [
      { run: 'npm run test:ps1-call', of: ['ps1'] },
      { run: 'npm run test:ps1-twin', of: ['ps1'] },
      { run: 'npm run test:ps1-gcc', of: ['ps1'] },
      { run: 'npm run test:ps1-match', of: ['ps1'] },
      { run: 'npm run test:ps1-libraries', of: ['ps1'] },
    ],
  },
  // the PlayStation's kit in C, proven against PCSX ReARMed with programs of the project's own; it ran in the
  // consoles part until its second program took that part past its 15 minutes (#1558). 25 minutes, as test:ps1-kit
  // and test:ps1-parts together reached the 15-minute limit under runner variance (#2326)
  { part: 'ps1 kit', minutes: 25, afterMerge: true, commands: [{ run: 'npm run test:ps1-kit', of: ['ps1'] }, { run: 'npm run test:ps1-parts', of: ['ps1'] }] },
  // a game made a function at a time, with the same program: match and twin keep each proof, and its tasks go by
  // them; a big game's tasks of functions, each under its stretch's issue, and no issue past what GitHub holds
  // under one; and a shared library of the project's own, proven in two made-up games at addresses of their own;
  // and match on the Nintendo 64, with IDO built from its translation's source
  {
    part: 'tasks',
    commands: [
      { run: 'npm run test:function-tasks', of: ['gba'] },
      { run: 'npm run test:function-homes', of: ['gba'] },
      { run: 'npm run test:libraries', of: ['gba'] },
      { run: 'npm run test:n64-match', of: ['n64'] },
    ],
  },
  // a game whose parts are its tasks, from its first day to its last task done, through the tools as they're
  // typed, with a program of the project's own on the Game Boy Advance and a stand-in for GitHub: prove's list
  // of each part held to what the program is known to run, and ready --task failing until each function has
  // its proof and the part's frames are the same. In a job of its own, as ready checks and builds the site three
  // times, near 20 minutes on a busy computer. 45 minutes, as by December it took 21 to 30 and was cut off at 30 on
  // three runs in a row (#2443)
  { part: 'part tasks', minutes: 45, afterMerge: true, commands: [{ run: 'npm run test:part-tasks -- gba', of: ['gba'] }] },
  // the same on the NES, with its program's Dreamport on the NES kit and its functions proven by the function check,
  // as far as the NES's tools reach (#1958), in a part of its own beside the Game Boy Advance's
  { part: 'part tasks nes', minutes: 25, commands: [{ run: 'npm run test:part-tasks -- nes', of: ['nes'] }] },
  // the PlayStation 2, in a job of its own as it took tasks near the 15-minute limit (#1695): Sony's own
  // compiler and assemblers, built from Sony's GPL source with the runner's clang, kept only if they make the
  // original compiler's objects, the tools' tables checked against them, and match on the console against a
  // program of the project's own that Sony's compiler and linker made; and its function check, with Play!'s own
  // processors built from its makers' source and a made-up program's functions run on each of them and checked
  // against their twins
  {
    part: 'ps2',
    commands: [
      { run: 'npm run test:ps2-gcc', of: ['ps2'] },
      { run: 'npm run test:ps2-match', of: ['ps2'] },
      { run: 'npm run test:ps2-call', of: ['ps2'] },
      { run: 'npm run test:ps2-twin', of: ['ps2'] },
    ],
  },
  // the Game Boy and the Game Boy Color: their kit in C, proven against Gambatte with a program of the project's
  // own as a game of each, every frame, and then every pixel and every sample of its sound; and their function
  // check, with Gambatte's own processor built from its makers' source and another program's functions run on
  // it and checked against their twins
  { part: 'game boy', commands: [{ run: 'npm run test:real-gb', of: ['gb', 'gbc'] }, { run: 'npm run test:gb-twin', of: ['gb', 'gbc'] }] },
  // the PlayStation 2's function check on the programs a disc has beside the one it boots, an IOP module, a second
  // program for the EE and vector unit 1's programs, in a job of its own as with it the part above took 8 to 12 of
  // its 15 minutes (#1744); it builds Play!'s processors and Sony's compiler again for itself
  { part: 'ps2 programs', commands: [{ run: 'npm run test:ps2-twin-programs', of: ['ps2'] }] },
  // the GameCube, as far as it goes with no emulator, which takes most of an hour to build and has a workflow of
  // its own: a made-up disc's code map, made, named and read through the tools as they're typed (#1944)
  { part: 'gamecube', commands: [{ run: 'npm run test:gamecube-codemap', of: ['gamecube'] }] },
];

// the consoles' own workflows, on Linux, Mac and Windows, and the consoles each is of. The commands of each are read
// from its file. 'also' is shared code a workflow was started by before the map, by name, which it keeps.
export const WORKFLOWS = {
  'gba.yml': { of: ['gba'] },
  'gb.yml': { of: ['gb', 'gbc'], also: ['tools/lib/part-functions.mjs', 'tools/lib/played.mjs'] },
  'nes.yml': { of: ['nes'] },
  'snes-n64.yml': { of: ['snes', 'n64'] },
  'nds.yml': { of: ['nds'] },
  'ps1.yml': { of: ['ps1'] },
  'mac.yml': { of: ['ps2'], also: ['tools/lib/sound.mjs'] },
  'psp.yml': { of: ['psp'], also: ['tools/lib/part-functions.mjs', 'tools/lib/proofs.mjs', 'tools/lib/wasm-fold.mjs', 'tools/ps2/twin.mjs'] },
  'gamecube.yml': { of: ['gamecube'], also: ['kit/copy/', 'tools/lib/jobs.mjs', 'tools/lib/run-reference.mjs'] },
  'launcher.yml': { of: [], owns: ['launcher/', 'tools/test/launcher-same.mjs'], also: ['tools/gba/windows.mjs', 'tools/lib/download.mjs', 'tools/lib/jobs.mjs', 'tools/lib/wasm2c.mjs', 'tools/lib/binaryen.mjs'] },
};

// Shared code that counts on every system, for a console's workflow: what every tool finds its files and its consoles
// by, how a program is built on Windows, and any file that asks which system it runs on, as one that builds a program
// or starts a browser does.
const EVERY_SYSTEM = ['kit/consoles.js', 'tools/lib/paths.mjs', 'tools/gba/windows.mjs'];
const asksSystem = text => /\bprocess\.platform\b|\bwin32\b|\bdarwin\b/.test(text);

// The files of kit/c/ that only a build for a computer reads: the program a game with no kit of its own runs as there,
// what switches a waiting game's stack, and every file of what stands in for the page there, whose names all start
// with host (host.c, host-disc.c, host-unpack.c and their headers). They start only what builds such a program
// (buildsForComputer), never an emulator's tests, which read the game as WebAssembly. A name that ends in * stands for
// every file in its folder whose name starts so, as GitHub reads it in a workflow's paths, so a new file of the host
// changes no workflow's file.
export const COMPUTER_ONLY = ['kit/c/native.c', 'kit/c/minicoro.h', 'kit/c/host*'];
/** The entry of COMPUTER_ONLY that `file` is, or null. */
export const computerOnly = file => COMPUTER_ONLY.find(path => (path.endsWith('*') ? starsMatch(path, file) : file === path)) ?? null;
// a path whose last part ends in *, as GitHub matches it: anything after it but a /
const starsMatch = (path, file) => file.startsWith(path.slice(0, -1)) && !file.slice(path.length - 1).includes('/');
const BUILDER = 'tools/lib/c.mjs';
const builders = new WeakMap();
// whether anything a target reaches builds a game for a computer, by calling the one function that does
function buildsForComputer(target, repo) {
  if (!builders.has(target)) builders.set(target, [...target.reaches].some(file => file !== BUILDER && /\bbuildNative\(/.test(repo.text(file) ?? '')));
  return builders.get(target);
}

// A file that tests reach but that starts none of them, with why. Keep this short: each one is a risk taken on purpose.
export const OWN_TESTS = {
  // prove, proofs and ready take from it only how a game's numbers are read, and new the table's row; the table itself,
  // and what a merge does to it, are tried by .github/readme/test.mjs, tools/test/merge-main.test.mjs and
  // readme --check, all in npm run check, and the consoles' workflows run in full every week
  'tools/readme.mjs': 'the status table, tried by npm run check',
};

// where a console's kit and tools are, when not in a folder of its own name, and how its tests' files start
const FOLDER = { gb: 'gbc' };
const TEST_NAME = { gbc: 'gb' };
const folderOf = id => FOLDER[id] ?? id;
// each emulator's patch in tools/libretro/, and the consoles whose emulator it changes
export const PATCHES = { fceumm: ['nes'], snes9x: ['snes'], gambatte: ['gb', 'gbc'], pcsx: ['ps1'], 'parallel-n64': ['n64'], play: ['ps2'], dolphin: ['gamecube'], melonds: ['nds'], ppsspp: ['psp'] };

// What a file reads beside the code it imports. A command that reaches the file on the left is started by a change under
// any of the folders on its right. BUILT is what the computer that runs a test compiles, C sources and headers, which
// can go wrong on one system alone, so it counts for the consoles' workflows too.
export const BUILT = {
  // every game in C is built on kit/c/, whatever its console
  'tools/lib/c.mjs': ['kit/c/'],
  // the Game Boy Advance's emulator and its checks in C, which other consoles' tools build on
  'tools/gba/build.mjs': ['kit/c/', 'tools/gba/', 'tools/lib/explore.h'],
  'tools/gba/windows.mjs': ['tools/gba/on-windows.h'],
  // the consoles' emulators: the host they share, its headers, and a new game's first files
  'tools/libretro/build.mjs': ['tools/libretro/', 'tools/lib/explore.h'],
  'tools/lib/new-game.mjs': ['tools/gba/new-game/', 'tools/libretro/new-game/'],
};
// SERVED is what a test's page is given in a browser, the same on every system, which Check tries on Linux.
export const SERVED = {
  'tools/lib/server.mjs': ['kit/c/', 'kit/copy/', 'public/'],
  'tools/lib/preview.mjs': ['tools/preview/'],
  'tools/capture.mjs': ['tools/capture/'],
};
// LAUNCHER is what the native launcher's unit tests read, build or start beside their imports (launcherReaches).
// A path ending in / covers every non-doc file under that folder; an exact path matches itself, so a game's entry.md
// counts while its README.md and LICENSE do not (#2846).
const PARITY_GAMES = [
  'crash-bandicoot-purple',
  'ghosts-n-goblins',
  'mega-man',
  'sonic-advance',
  'sonic-advance-2',
  'sonic-advance-3',
  'sonic-battle',
  'the-sims',
];
export const LAUNCHER = [...new Set([
  'launcher/',
  'kit/c/',
  'kit/gba/c/',
  'kit/nes/c/',
  'kit/copy/',
  'kit/consoles.js',
  'kit/gba/report.js',
  'worker/',
  'src/lib/players.ts',
  'src/styles/tokens.css',
  'src/scripts/label-rows.mjs',
  'src/scripts/label-scenes/',
  'src/lib/achievements-parse.mjs',
  'src/lib/entries.mjs',
  'public/media/',
  // the built site opening the launcher (launcher-parity.test.mjs)
  'public/_headers',
  'public/boot.js',
  'public/to-launcher.js',
  'src/components/Launcher.astro',
  'src/integrations/launcher.mjs',
  'tools/lib/wasm2c.mjs',
  'tools/lib/wasm-compile-worker.mjs',
  'tools/lib/binaryen.mjs',
  'tools/lib/clang.mjs',
  'tools/lib/shared.mjs',
  'tools/lib/at-once.mjs',
  'tools/lib/libraries.mjs',
  'tools/lib/proof-files.mjs',
  'games/sonic-advance/c/proof/original.json',
  'games/sonic-rush/entry.md',
  'games/sonic-battle/c/proof/original.json',
  'games/sonic-battle/c/src/',
  'games/sonic-battle/c/proof/libraries.json',
  'games/ghosts-n-goblins/proof/',
  'games/ghosts-n-goblins/c/proof/',
  'games/ghosts-n-goblins/c/src/',
  // the games launcher/parity.mjs builds stub modules for and reads catalog entries and proof summaries from
  ...PARITY_GAMES.flatMap(id => [
    `games/${id}/entry.md`,
    `games/${id}/proof/original.json`,
    `games/${id}/proof/code-map.json`,
    `games/${id}/proof/parts.json`,
    `games/${id}/proof/port-map.json`,
    `games/${id}/proof/progress.json`,
    `games/${id}/c/proof/port-map.json`,
    `games/${id}/c/proof/progress.json`,
    `games/${id}/src/achievements/list.js`,
  ]),
])];
const LAUNCHER_TEST = /^tools\/test\/launcher-[^/]+\.test\.mjs$/;
const LAUNCHER_SHARED = 'tools/test/launcher-shared.mjs';
const LAUNCHER_STOPS = new Set(['tools/lib/c.mjs', 'tools/reports.mjs']);
const matchesLauncher = file => LAUNCHER.some(path => (path.endsWith('/') ? file.startsWith(path) && !docOf(file) : file === path));

const INSTALLED = ['package.json', 'package-lock.json', '.node-version', '.npmrc'];
const EVERYTHING = [...INSTALLED, '.github/workflows/check.yml', '.github/workflows/after-merge.yml', '.github/checks/', '.github/stack/'];
// what only the light part reads: the docs, the commands for coding agents, and GitHub's own files
const LIGHT = ['docs/', 'tools/commands/', '.claude/', '.agents/', '.gemini/', '.github/', '.gitignore', '.gitattributes', 'LICENSE'];
// the site's own files, which its build reads
const SITE = ['src/', 'public/', 'worker/', 'astro.config.mjs', 'tsconfig.json', 'wrangler.jsonc', 'forge.json'];

const under = (file, paths) => paths.some(path => (path.endsWith('/') ? file.startsWith(path) : file === path));
const isCode = file => /\.(?:mjs|js)$/.test(file);

// the script a command runs, as package.json names it
export const scriptOf = run => /^npm run ([\w:-]+)/.exec(run)?.[1] ?? null;

/**
 * The repository as these answers read it: its tracked files and the text of each. A test gives its own.
 * @param {string} [root] where the repository is
 */
export function repository(root = process.cwd()) {
  const files = execFileSync('git', ['ls-files', '-z'], { cwd: root, encoding: 'utf8', maxBuffer: 2 ** 26 }).split('\0').filter(Boolean);
  const kept = new Map();
  return {
    files,
    text(file) {
      if (!kept.has(file)) {
        try {
          kept.set(file, readFileSync(posix.join(root.replaceAll('\\', '/'), file), 'utf8'));
        } catch {
          kept.set(file, null);
        }
      }
      return kept.get(file);
    },
  };
}

const DP = 'tools/dp.mjs';
const startsTools = text => /['"`]dp\.mjs['"`]/.test(text);

// The files a file's code names: each import, and each path to a script it writes as text, as a worker's or a table of
// one for each console. A path with a part filled in when it runs stands for every script in its folder, but in
// tools/dp.mjs, whose tool is the one it's asked for (toolsStarted). A file that starts the proof tools names tools/dp.mjs.
export function named(file, text, files) {
  const found = new Set();
  const folder = posix.dirname(file);
  for (const [, path] of text.matchAll(/['"`](\.{1,2}\/[^'"`\s]*?\.m?js)['"`]/g)) {
    const filled = path.indexOf('${');
    if (filled >= 0 && file === DP) continue;
    if (filled < 0) {
      found.add(posix.normalize(posix.join(folder, path)));
      continue;
    }
    const inside = `${posix.normalize(posix.join(folder, path.slice(0, path.lastIndexOf('/', filled) + 1))).replace(/\/+$/, '')}/`;
    for (const each of files) if (each.startsWith(inside) && !each.slice(inside.length).includes('/') && isCode(each)) found.add(each);
  }
  if (startsTools(text)) found.add(DP);
  return found;
}

// the proof tools, as tools/dp.mjs lists them
export const toolsOf = repo => [...(repo.text(DP) ?? '').matchAll(/^ {2}(\w+): '/gm)].map(([, tool]) => tool);

// The tools a set of files can start: each one that a test among them, or a file that starts the tools, writes the name
// of as a word of its own in quotes, alone or first in a line of words, as the tools are started by their name. A name
// that is also a common word, such as new or read, counts whenever it's written so, which starts a test too often and
// never too seldom.
export function toolsStarted(seen, repo) {
  const texts = [...seen].filter(file => file !== DP).map(file => [file, repo.text(file) ?? '']).filter(([file, text]) => file.startsWith('tools/test/') || startsTools(text));
  return toolsOf(repo).filter(tool => texts.some(([, text]) => new RegExp(`['"\`]${tool}(?:['"\`]|\\s)`).test(text))).map(tool => `tools/${tool}.mjs`);
}

// every file a script reaches: itself, what it names, and what those name. A file that is named and isn't there stays,
// so taking one away starts the tests that named it.
export function reached(entries, repo) {
  const seen = new Set();
  const queue = [...entries];
  while (queue.length) {
    while (queue.length) {
      const file = queue.pop();
      if (seen.has(file)) continue;
      seen.add(file);
      const text = repo.text(file);
      if (text !== null) queue.push(...named(file, text, repo.files));
    }
    // the tools it starts, which may start others
    if (seen.has(DP)) queue.push(...toolsStarted(seen, repo).filter(file => !seen.has(file)));
  }
  for (const own of Object.keys(OWN_TESTS)) seen.delete(own);
  return seen;
}

// What a console's workflow reaches: its tests' scripts and the tests' files those reach, what each of them names
// itself, and each tool they start by name, but not what those go on to import, which Check tries on every pull request,
// unless it counts on every system.
export function near(entries, repo, of = []) {
  const all = reached(entries, repo);
  // another console's own code counts only when a test names it
  const anothers = file => consolesOwning(file).length > 0 && !consolesOwning(file).some(id => of.includes(id));
  const tests = [...entries, ...[...all].filter(file => file.startsWith('tools/test/'))];
  const found = new Set(tests);
  for (const file of all) if (EVERY_SYSTEM.includes(file) || (asksSystem(repo.text(file) ?? '') && !anothers(file))) found.add(file);
  for (const file of tests) for (const each of named(file, repo.text(file) ?? '', repo.files)) found.add(each);
  if (found.has(DP)) for (const tool of toolsStarted(new Set(tests), repo)) found.add(tool);
  for (const own of Object.keys(OWN_TESTS)) found.delete(own);
  return found;
}

// What the launcher's unit tests, their shared helper and launcher/**/*.mjs import, and what those import in turn,
// stopping at tools/lib/c.mjs and tools/reports.mjs, so those two count themselves and what they import doesn't (#2846).
export function launcherReaches(repo) {
  const seeds = [
    ...repo.files.filter(file => LAUNCHER_TEST.test(file) || /^launcher\/.*\.mjs$/.test(file)),
    ...(repo.files.includes(LAUNCHER_SHARED) ? [LAUNCHER_SHARED] : []),
  ];
  const found = new Set(['tools/test/unit.mjs', ...seeds]);
  // a Set goes on to what's added while it's read, so each file it finds is followed too
  for (const file of found) {
    if (LAUNCHER_STOPS.has(file) || file === 'tools/test/unit.mjs') continue;
    const text = repo.text(file);
    if (text === null) continue;
    for (const each of named(file, text, repo.files)) found.add(each);
  }
  for (const own of Object.keys(OWN_TESTS)) found.delete(own);
  return found;
}

// the files a script of package.json starts with
export function entriesOf(script, scripts) {
  return [...String(scripts[script] ?? '').matchAll(/\bnode (tools\/[\w./-]+\.mjs)/g)].map(([, file]) => file);
}

// the commands a workflow's file runs: its tests, the scripts it starts by their path, and the proof tools
export function workflowEntries(text, scripts) {
  const entries = new Set();
  for (const [, script] of text.matchAll(/\bnpm run (test:[\w-]+)/g)) for (const entry of entriesOf(script, scripts)) entries.add(entry);
  // tools/test/unit.mjs runs unit tests already checked on Linux, so invoking it in a workflow does not widen its paths
  for (const [, file] of text.matchAll(/\bnode (tools\/[\w./-]+\.mjs)/g)) if (file !== 'tools/test/unit.mjs') entries.add(file);
  for (const [, tool] of text.matchAll(/\bnpm run dp -- (\w+)/g)) entries.add(DP).add(`tools/${tool}.mjs`);
  return [...entries];
}

/**
 * Everything that can be started, each with the files it reaches: Check's commands, and each console's workflow.
 * A command of Check reaches every file its script does, however far. A console's workflow runs the same kind of tests
 * again on Mac and Windows, where what can go wrong alone is what those systems build and the console's own code, so it
 * reaches only what its tests name themselves and the shared code that counts on every system (near).
 * @param {{ files: string[], text: (file: string) => string | null }} repo
 */
export function targets(repo) {
  const scripts = JSON.parse(repo.text('package.json')).scripts;
  const commands = PARTS.flatMap(({ part, commands: list }) => list.map(command => {
    const script = scriptOf(command.run);
    // a test reaches what its script does; the light part, the launcher part and the build have rules of their own
    const entries = !command.launcher && script?.startsWith('test:') ? entriesOf(script, scripts) : [];
    const reaches = command.launcher ? launcherReaches(repo) : reached(entries, repo);
    return { ...command, part, of: command.of ?? [], reaches, served: !command.launcher, everything: EVERYTHING, games: true };
  }));
  const workflows = Object.entries(WORKFLOWS).map(([name, { of, owns = [], also = [] }]) => {
    const file = `.github/workflows/${name}`;
    const entries = workflowEntries(repo.text(file) ?? '', scripts);
    return { workflow: name, file, of, owns, reaches: near(entries, repo, of), served: false, everything: [...INSTALLED, file, ...also], games: false };
  });
  return { commands, workflows };
}

// the consoles that own a file: their kit's and tools' folders, their tests, their emulator's patch and their picture
export function consolesOwning(file) {
  const patch = /^tools\/libretro\/([^/]+)\.patch$/.exec(file)?.[1];
  if (patch) return PATCHES[patch] ?? [];
  const folder = /^(?:kit|tools)\/([^/]+)\//.exec(file)?.[1];
  const picture = /^public\/systems\/([^/]+)\.svg$/.exec(file)?.[1];
  const test = /^tools\/test\/(part-tasks\/)?([^/]+)/.exec(file);
  return IDS.filter(id => {
    if (folder === folderOf(id) || picture === id) return true;
    if (!test) return false;
    const name = TEST_NAME[id] ?? id;
    const starts = test[1] ? [name] : [`${name}-`, `made-up-${name}`, `real-${name}`];
    return starts.some(start => test[2].startsWith(start) && /^(?:[.-]|$)/.test(test[2].slice(start.length - (start.endsWith('-') ? 1 : 0))));
  });
}

/**
 * The console a game in games/ is for, as its entry's platform names it, or null when nothing says.
 * @param {string} game
 * @param {{ text: (file: string) => string | null }} repo
 */
export function consolesOfGame(game, repo) {
  const platform = /^platform:\s*["']?(.+?)["']?\s*$/m.exec(repo.text(`games/${game}/entry.md`) ?? '')?.[1];
  const ids = IDS.filter(id => CONSOLES[id].name === platform);
  return ids.length ? ids : null;
}

/**
 * Whether a change to a file starts a target, one of targets()'s.
 * @returns {boolean}
 */
export function starts(file, target, repo) {
  // the launcher's unit tests, their shared helper and the unit runner start the launcher part alone, never emulators
  // or workflows; every other unit test runs in the light part alone
  if (LAUNCHER_TEST.test(file) || file === LAUNCHER_SHARED || file === 'tools/test/unit.mjs') return Boolean(target.launcher);
  if (file.endsWith('.test.mjs') || /^\.github\/[^/]+\/test\.mjs$/.test(file)) return false;
  if (under(file, target.everything)) return true;
  if (file in OWN_TESTS) return false;
  // the site opens the launcher, which its build makes (src/integrations/launcher.mjs)
  if (target.site && file.startsWith('launcher/') && !docOf(file)) return true;
  if (target.launcher) {
    if (matchesLauncher(file) || target.reaches.has(file)) return true;
    if (file.startsWith('games/') || under(file, SITE) || under(file, LIGHT) || file.endsWith('.md') || file.startsWith('launcher/')) return false;
    if (file.startsWith('kit/')) {
      if (file === 'kit/consoles.js' || docOf(file) || file.startsWith('kit/copy/') || file.startsWith('kit/c/')) return false;
      return consolesOwning(file).length === 0;
    }
    if (file.startsWith('tools/')) {
      if (under(file, LIGHT) || file.endsWith('.md') || file.endsWith('.test.mjs')) return false;
      if (consolesOwning(file).length) return false;
      const beside = /^tools\/test\/([^/.]+)[/.]/.exec(file)?.[1];
      if (beside && repo.files.includes(`tools/test/${beside}.mjs`)) return false;
      if (beside && repo.files.some(each => /^tools\/test\/[^/]+\.mjs$/.test(each) && (repo.text(each) ?? '').includes(beside))) return false;
      const known = [BUILT, SERVED].some(table => Object.values(table).some(paths => under(file, paths)));
      return !known && !(isCode(file) && !/^tools\/test\/[^/]+\//.test(file));
    }
    return true;
  }
  const shares = ids => ids.some(id => target.of.includes(id));
  // what reads the folder the file is in, beside what imports it
  const reads = table => Object.entries(table).some(([reader, paths]) => target.reaches.has(reader) && under(file, paths));
  const read = reads(BUILT) || (target.served && reads(SERVED));
  if (target.reaches.has(file)) return true;

  const game = /^games\/([^/]+)\//.exec(file)?.[1];
  if (game) {
    // a game is on the site, and its own proof files are checked by npm run check and npm run build;
    // the consoles' synthetic tests and workflows read no game, and only what builds the games' proofs again does,
    // for its own consoles' games and one whose console nothing says
    if (target.proofs && !docOf(file)) return shares(consolesOfGame(game, repo) ?? target.of);
    return Boolean(target.site);
  }
  if (file.startsWith('kit/')) {
    if (target.site) return true;
    // reached by its imports, as the code it is, or by nothing; how a page reads a copy of a game is served to it too
    if (file === 'kit/consoles.js') return false;
    // a kit's docs and license, its notes and its libraries' notices among them, build and run nothing: npm run check
    // reads them (libraries, notes and kit --check), and the tools ask of a kit's README only whether it's there. A
    // console's README started every test of the console, and the table of Dreamports' pull request, which writes the
    // map of shared code into kit/gba/README.md, waited on the Game Boy Advance's longer than it waits (#2443)
    if (docOf(file)) return false;
    if (file.startsWith('kit/copy/')) return read && isCode(file);
    const owners = consolesOwning(file);
    if (owners.length) return shares(owners);
    // what every console's kit in C is built on starts the tests that build a game in C or serve one, and a kit for a
    // console nothing here knows starts everything
    if (!file.startsWith('kit/c/')) return true;
    if (computerOnly(file)) return buildsForComputer(target, repo);
    return read;
  }
  if (file.startsWith('tools/')) {
    // the docs, and the tests npm run check runs by itself, which no other test imports
    if (under(file, LIGHT) || file.endsWith('.md') || file.endsWith('.test.mjs')) return false;
    const owners = consolesOwning(file);
    if (/^tools\/libretro\/[^/]+\.patch$/.test(file)) return shares(owners);
    if (shares(owners) || read) return true;
    // beside a test, the files of its name: tools/test/twin/ and tools/test/made-up-game.c go with their .mjs
    const beside = /^tools\/test\/([^/.]+)[/.]/.exec(file)?.[1];
    if (beside && repo.files.includes(`tools/test/${beside}.mjs`)) return target.reaches.has(`tools/test/${beside}.mjs`);
    // or the files a test names in its text, as tools/test/stand-in/ and tools/test/made-up-core.c are
    if (beside) {
      const naming = repo.files.filter(each => /^tools\/test\/[^/]+\.mjs$/.test(each) && (repo.text(each) ?? '').includes(beside));
      if (naming.length) return naming.some(each => target.reaches.has(each));
    }
    // code is reached by its imports, or by nothing; anything else that no rule above knows starts everything
    const known = owners.length || [BUILT, SERVED].some(table => Object.values(table).some(paths => under(file, paths)));
    return !known && !(isCode(file) && !/^tools\/test\/[^/]+\//.test(file));
  }
  if (under(file, SITE)) {
    if (target.site) return true;
    if (file.startsWith('public/systems/')) return shares(consolesOwning(file));
    // the games' recordings are the site's alone; the rest of public/ is served to a page that plays a game
    return read && !file.startsWith('public/media/');
  }
  if (under(file, LIGHT) || file.endsWith('.md')) return false;
  if (file.startsWith('launcher/')) {
    if (file.endsWith('/LICENSE')) return false;
    if (target.owns && under(file, target.owns)) return true;
    return buildsForComputer(target, repo);
  }
  return true;
}

// docs and licenses alone: entry.md is game metadata read by the site and launcher, not a doc
const isDoc = file => file.startsWith('docs/') || (docOf(file) !== null && posix.basename(file) !== 'entry.md');

// a game's proof/original.json, which says what it's measured on
const SUMMARY = /^games\/[^/]+\/(?:c\/)?proof\/original\.json$/;

/**
 * Whether a game's proof/original.json says all it did before but for its `compiler`, which only match reads and the
 * launcher's tests don't (#2849). False when either isn't there or can't be read.
 * @param {string | null} before
 * @param {string | null} now
 */
export function onlyCompiler(before, now) {
  const rest = text => {
    const { compiler: _, ...others } = JSON.parse(text);
    return JSON.stringify(others);
  };
  try {
    return before !== null && now !== null && rest(before) === rest(now);
  } catch {
    return false;
  }
}

/** Of these files, each game's proof/original.json that changed only its `compiler` since `textBefore` gives it. */
export async function compilersAlone(changed, repo, textBefore) {
  const found = new Set();
  for (const file of changed.filter(each => SUMMARY.test(each))) if (onlyCompiler(await textBefore(file), repo.text(file))) found.add(file);
  return found;
}

/**
 * What a pull request that changed these files starts in Check: each part with the commands to run in it, and why.
 * With afterMerge, the slow parts After merge runs on main instead, plus parts marked onMain for any push that changes
 * anything but docs or in the week's full run (#2447, #2846).
 * @param {string[] | null} changed the files, or null when nobody knows them, which starts everything
 * `compilers` are the changed files that start no launcher part, as compilersAlone finds them.
 */
export function partsFor(changed, repo, { commands } = targets(repo), { afterMerge = false, compilers = new Set() } = {}) {
  const parts = [], why = [];
  for (const { part, minutes, afterMerge: slow = false, onMain = false } of PARTS) {
    if (afterMerge ? !(slow || onMain) : slow) continue;
    const runs = [];
    for (const command of commands.filter(each => each.part === part)) {
      const first = command.always
        ? 'every pull request'
        : changed === null
          ? 'the changed files aren\'t known'
          : afterMerge && onMain
            ? changed.find(file => !isDoc(file))
            : changed.find(file => starts(file, command, repo) && !(command.launcher && compilers.has(file)));
      if (first === undefined) continue;
      runs.push(command.run);
      why.push({ part, run: command.run, first });
    }
    if (runs.length) parts.push({ part, ...(minutes ? { minutes } : {}), run: runs.join('\n') });
  }
  return { parts, why };
}

/**
 * Whether a pull request that changes a file starts a console's workflow: only when the file is the console's own, its
 * workflow's file, its kit, its tools, its tests, its emulator's patch or its picture, and starts the workflow at all.
 * A file that asks which system it runs on is no exception unless it's the console's, as tools/gba/windows.mjs is the
 * Game Boy Advance's: one rule, and main tries the rest on every system as soon as they merge.
 */
export function ownOf(file, workflow, repo) {
  const own = file === workflow.file || (workflow.owns && under(file, workflow.owns)) || consolesOwning(file).some(id => workflow.of.includes(id));
  return own && starts(file, workflow, repo);
}

/**
 * The console workflows a change to these files starts, by their file's name: in a pull request, or with merged, once
 * it's on main.
 */
export function workflowsFor(changed, repo, { workflows } = targets(repo), { merged = false } = {}) {
  const begins = merged ? starts : ownOf;
  return workflows.filter(workflow => changed.some(file => begins(file, workflow, repo))).map(({ workflow }) => workflow);
}

// a file that says and builds nothing, which a folder may hold and still stand for its files
const DOCS = { '*.md': file => file.endsWith('.md'), LICENSE: file => posix.basename(file) === 'LICENSE' };
const docOf = file => Object.keys(DOCS).find(kind => DOCS[kind](file)) ?? null;

// The paths that start a workflow, for GitHub to read: every tracked file that starts it, with a folder standing for its
// files when all of them do, so a new file in it starts the workflow too and changes no workflow's file. A folder's docs
// and license don't keep it from that: when none of a kind starts the workflow, the kind is left out again after the
// folder, as GitHub reads a path that starts with ! (the last path a file matches decides). The same goes for a file
// only a build for a computer reads. `begins` is what decides: starts for main, ownOf for a pull request.
export function pathsOf(workflow, repo, begins = starts) {
  const set = new Set(repo.files.filter(file => begins(file, workflow, repo)));
  // a file a script names that isn't there yet, or any more
  for (const file of workflow.reaches) if (!repo.files.includes(file) && begins(file, workflow, repo)) set.add(file);
  const tree = new Map();
  for (const file of repo.files) {
    const kind = docOf(file) ?? (computerOnly(file) ? 'apart' : 'code');
    for (let folder = posix.dirname(file); folder !== '.'; folder = posix.dirname(folder)) {
      const counted = tree.get(folder) ?? {};
      const of = counted[kind] ??= { all: 0, started: 0, left: [] };
      of.all++;
      if (set.has(file)) of.started++;
      else of.left.push(file);
      tree.set(folder, counted);
    }
  }
  // every file of its code starts the workflow, and of each kind of doc either all of them or none
  const whole = folder => {
    const { code, apart: _, ...docs } = tree.get(folder) ?? {};
    return Boolean(code) && code.started === code.all && Object.values(docs).every(({ all, started }) => started === 0 || started === all);
  };
  const paths = new Set(), left = new Set();
  for (const file of set) {
    let top = null;
    for (let folder = posix.dirname(file); folder !== '.'; folder = posix.dirname(folder)) if (whole(folder)) top = folder;
    paths.add(top ? `${top}/**` : file);
    if (!top) continue;
    const { code: _, apart, ...docs } = tree.get(top);
    for (const each of apart?.left ?? []) left.add(`!${computerOnly(each)}`);
    for (const [kind, { started }] of Object.entries(docs)) if (!started) left.add(`!${top}/**/${kind}`);
  }
  return [...[...paths].sort(), ...[...left].sort()];
}

/** Whether a file is under a workflow's paths, as GitHub reads them: the last path it matches decides. */
export function covers(paths, file) {
  let covered = false;
  for (const path of paths) {
    const not = path.startsWith('!');
    const [, folder, kind] = /^!?(?:(.*?)\/\*\*)?(?:\/?(.*))?$/.exec(path);
    const inside = folder === undefined || file.startsWith(`${folder}/`);
    const matches = folder === undefined ? (kind.endsWith('*') ? starsMatch(kind, file) : file === kind) : inside && (!kind || DOCS[kind]?.(file));
    if (matches) covered = !not;
  }
  return covered;
}

const PATHS = /^( {2}(pull_request|push):\n(?: {4}(?!paths:).*\n)*? {4}paths:\n)(?: {6}- .*\n)+/gm;

// a workflow's text with these paths as what starts it: `pull` on a pull request, and `main` once it's merged
export function withPaths(text, pull, main = pull) {
  const lines = paths => paths.map(path => `      - '${path}'\n`).join('');
  return text.replace(PATHS, (_, head, on) => head + lines(on === 'push' ? main : pull));
}

/** Each console workflow whose paths aren't what the map gives, with what they should be. */
export function stalePaths(repo, { workflows } = targets(repo)) {
  const stale = [];
  for (const workflow of workflows) {
    const file = `.github/workflows/${workflow.workflow}`;
    const text = repo.text(file);
    const fresh = withPaths(text, pathsOf(workflow, repo, ownOf), pathsOf(workflow, repo));
    if (fresh !== text) stale.push({ file, fresh });
  }
  return stale;
}

// what GitHub's API answers, as .github/stack/stack.mjs asks it
async function changedFiles({ repository: name, token, number }) {
  const { github } = await import('../stack/stack.mjs');
  const files = await github({ repository: name, token }).list(`/pulls/${number}/files`);
  // GitHub lists 3,000 files of a pull request and no more
  if (files.length >= 3000) return null;
  return files.flatMap(file => [file.filename, file.previous_filename]).filter(Boolean);
}

// a file's text at a commit, from GitHub, or null when it isn't there or GitHub doesn't say, which starts what it would
async function textAt({ repository: name, token, file, commit }) {
  const { github } = await import('../stack/stack.mjs');
  try {
    const held = await github({ repository: name, token }).get(`/contents/${file}?ref=${commit}`);
    return held?.encoding === 'base64' ? Buffer.from(held.content, 'base64').toString('utf8') : null;
  } catch {
    return null;
  }
}

// a file's text on the main this folder last fetched, for --say, or null when it isn't there
function onMain(file) {
  try {
    return execFileSync('git', ['show', `origin/main:${file}`], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore'] });
  } catch {
    return null;
  }
}

// the files a push to main changed, from GitHub's comparison of the commits before and after it, or null when nobody
// can say: the week's run, a run by hand, a new branch, or a push past the 300 files the comparison lists
async function pushedFiles({ repository: name, token, before, after }) {
  if (!before || !after || /^0+$/.test(before)) return null;
  const { github } = await import('../stack/stack.mjs');
  const files = (await github({ repository: name, token }).get(`/compare/${before}...${after}`))?.files;
  if (!Array.isArray(files) || files.length >= 300) return null;
  return files.flatMap(file => [file.filename, file.previous_filename]).filter(Boolean);
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [option, ...rest] = process.argv.slice(2);
  const repo = repository();
  if (option === '--write') {
    const stale = stalePaths(repo);
    for (const { file, fresh } of stale) writeFileSync(file, fresh);
    console.log(stale.length ? `Wrote the paths of ${stale.map(({ file }) => file).join(', ')}.` : 'Every console workflow\'s paths are as the map gives them.');
  } else if (option === '--say') {
    const all = targets(repo);
    const compilers = await compilersAlone(rest, repo, onMain);
    const { parts } = partsFor(rest, repo, all, { compilers });
    for (const { part, run } of parts) console.log(`Check (${part}): ${run.split('\n').map(each => each.replace('npm run ', '')).join(', ')}`);
    const { parts: later } = partsFor(rest, repo, all, { afterMerge: true });
    for (const { part, run } of later) console.log(`After merge (${part}): ${run.split('\n').map(each => each.replace('npm run ', '')).join(', ')}`);
    const others = workflowsFor(rest, repo, all);
    console.log(others.length ? `Workflows: ${others.join(', ')}` : 'No console workflow.');
    const merged = workflowsFor(rest, repo, all, { merged: true });
    console.log(merged.length ? `On main, once merged: ${merged.join(', ')}` : 'No console workflow on main.');
  } else {
    // Check on a pull request, with no option, or After merge on main, with --after-merge (#2447)
    const afterMerge = option === '--after-merge';
    const [where, what] = afterMerge ? ['After merge', 'the push'] : ['Check', 'the pull request'];
    let said;
    try {
      const event = JSON.parse(readFileSync(process.env.GITHUB_EVENT_PATH, 'utf8'));
      const from = { repository: process.env.GITHUB_REPOSITORY, token: process.env.GH_TOKEN };
      const number = event.pull_request?.number;
      const changed = afterMerge ? await pushedFiles({ ...from, before: event.before, after: event.after }) : number ? await changedFiles({ ...from, number }) : null;
      const base = event.pull_request?.base?.sha;
      const compilers = changed && base ? await compilersAlone(changed, repo, file => textAt({ ...from, file, commit: base })) : new Set();
      said = partsFor(changed, repo, targets(repo), { afterMerge, compilers });
      console.log(changed ? `${afterMerge ? 'The push' : 'The pull request'} changes ${changed.length} files.` : 'Nobody knows which files changed, so every part runs.');
    } catch (error) {
      console.log(`::warning title=Checks::What ${what} changes couldn't be worked out, so every part runs. ${String(error.message).replace(/\s+/g, ' ').slice(0, 300)}`);
      said = partsFor(null, repo, { commands: PARTS.flatMap(({ part, commands }) => commands.map(command => ({ ...command, part }))) }, { afterMerge });
    }
    const lines = said.why.map(({ part, run, first }) => `${where} (${part}) runs ${run.replace('npm run ', '')}: ${first}`);
    const left = PARTS.filter(each => (afterMerge ? Boolean(each.afterMerge || each.onMain) : !each.afterMerge) && !said.parts.some(({ part }) => part === each.part)).map(({ part }) => part);
    if (left.length) lines.push(`Left out, as nothing ${what} changes reaches them: ${left.join(', ')}.`);
    if (!afterMerge) lines.push(`Not waited for here, as After merge runs them on main: ${PARTS.filter(each => each.afterMerge).map(({ part }) => part).join(', ')}.`);
    console.log(lines.join('\n'));
    if (process.env.GITHUB_STEP_SUMMARY) appendFileSync(process.env.GITHUB_STEP_SUMMARY, `${lines.map(line => `- ${line}`).join('\n')}\n`);
    if (process.env.GITHUB_OUTPUT) appendFileSync(process.env.GITHUB_OUTPUT, `parts=${JSON.stringify(said.parts)}\n`);
  }
}

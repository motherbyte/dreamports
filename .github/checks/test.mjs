// Tests of which checks a pull request starts (checks.mjs): what a change to the docs, to a tool, to a game and to a kit
// starts and leaves out, that nothing a test's script imports escapes that test, that every command of Check is in the
// map and every console's workflow has the paths the map gives it, and how Check's workflow reads the answer.
// npm run check runs them, against the repository as it is and against made-up ones.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { posix } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { parse } from 'yaml';
import { CONSOLES } from '../../kit/consoles.js';
import { BUILT, IDS, LAUNCHER, OWN_TESTS, PARTS, COMPUTER_ONLY, compilersAlone, computerOnly, PATCHES, SERVED, WORKFLOWS, consolesOfGame, consolesOwning, covers, launcherReaches, named, onlyCompiler, ownOf, partsFor, pathsOf, reached, repository, scriptOf, stalePaths, starts, targets, toolsStarted, withPaths, workflowsFor } from './checks.mjs';
import { matchesUnit, selectUnitTests, unitTests } from '../../tools/test/unit.mjs';

const ROOT = fileURLToPath(new URL('../../', import.meta.url));
const repo = repository(ROOT);
const all = targets(repo);
const scripts = JSON.parse(repo.text('package.json')).scripts;

// what a change to these files reaches, in Check on its pull request and in the slow parts After merge runs on main,
// in Check's order of parts, as "part: script script", and the commands alone (#2447, #2846)
const order = part => PARTS.findIndex(each => each.part === part);
const isSlow = part => Boolean(PARTS.find(each => each.part === part)?.afterMerge);
const reach = files => [...partsFor(files, repo, all).parts, ...partsFor(files, repo, all, { afterMerge: true }).parts.filter(({ part }) => isSlow(part))].sort((a, b) => order(a.part) - order(b.part));
const started = (...files) => reach(files).map(({ part, run }) => `${part}: ${run.split('\n').map(scriptOf).join(' ')}`);
const commands = (...files) => reach(files).flatMap(({ run }) => run.split('\n'));
const partsOf = (...files) => reach(files).map(({ part }) => part);

// a made-up repository: its files and their text
const made = files => ({ files: Object.keys(files), text: file => files[file] ?? null });
// the console workflows a change starts in a pull request, and once it's on main
const pulled = (...files) => workflowsFor(files, repo, all);
const merged = (...files) => workflowsFor(files, repo, all, { merged: true });
const EVERY = Object.keys(WORKFLOWS).sort();

test('a change to the docs alone starts only the light part', () => {
  assert.deepEqual(started('docs/STATUS.md', 'README.md', 'docs/HISTORY.md', 'docs/progress/sonic-advance.svg'), ['light: check']);
  assert.deepEqual(started('CONTRIBUTING.md', 'tools/README.md', 'AGENTS.md', '.github/ISSUE_TEMPLATE/task.yml'), ['light: check']);
  assert.deepEqual(started('tools/commands/dreamport.md', '.claude/skills/dreamport/SKILL.md'), ['light: check']);
  assert.deepEqual(pulled('docs/STATUS.md', 'README.md', 'tools/README.md'), []);
  assert.deepEqual(merged('docs/STATUS.md', 'README.md', 'tools/README.md', 'kit/c/README.md', 'kit/c/LICENSE'), []);
});

test('the status table\'s tool and its tests start no emulator', () => {
  // what #2041 changed
  const changed = ['docs/STATUS.md', 'README.md', 'games/README.md', 'docs/HISTORY.md', 'tools/readme.mjs', 'tools/test/merge-main.test.mjs'];
  assert.deepEqual(started(...changed), ['light: check']);
  assert.deepEqual(workflowsFor(changed, repo, all), []);
  // each file that starts none of the tests it's reached by has tests of its own in npm run check
  const checkRunner = scripts.check.includes('tools/check.mjs') ? readFileSync(new URL('../../tools/check.mjs', import.meta.url), 'utf8') : scripts.check;
  for (const file of Object.keys(OWN_TESTS)) {
    assert.ok(repo.files.includes(file), `${file} is in OWN_TESTS and isn't a file`);
    const tool = file.slice('tools/'.length, -'.mjs'.length);
    const runsTool = scripts.check.includes(`dp.mjs ${tool} --check`) || checkRunner.includes(`['${tool}', './${tool}.mjs']`);
    assert.ok(runsTool, `npm run check doesn't run ${file}'s own check`);
  }
});

test('a tool the tests start is theirs, and one they never start is not',() => {
  // prove is started by the tests of the kits, and help by none
  assert.ok(partsOf('tools/prove.mjs').includes('ps1 kit') && partsOf('tools/prove.mjs').includes('part tasks'));
  assert.deepEqual(started('tools/help.mjs'), ['light: check']);
  assert.deepEqual(started('tools/commands.mjs'), ['light: check']);
  // unit tests run in npm run check alone, and are auto-discovered without editing package.json
  assert.deepEqual(started('tools/test/new-unit.test.mjs'), ['light: check']);
  assert.deepEqual(workflowsFor(['tools/test/new-unit.test.mjs'], repo, all), []);
  assert.deepEqual(started('.github/checks/test.mjs', '.github/stack/test.mjs'), ['light: check']);
  assert.deepEqual(workflowsFor(['.github/checks/test.mjs'], repo, all), []);
  assert.deepEqual(started('tools/test/unit.mjs'), ['light: check', 'launcher: test:launcher']);
  assert.deepEqual(workflowsFor(['tools/test/unit.mjs'], repo, all), []);
  assert.deepEqual(merged('tools/test/unit.mjs'), []);
  const discovered = unitTests(ROOT);
  const trackedTests = repo.files.filter(file => /^\.github\/[^/]+\/test\.mjs$/.test(file) || /^tools\/test\/[^/]+\.test\.mjs$/.test(file)).sort();
  for (const file of trackedTests) assert.ok(discovered.includes(file), `${file} was not discovered by unitTests`);
});

test('a game starts only the light check, the site\'s build and its own proofs built again, and no console\'s tests', () => {
  for (const file of ['games/mega-man/c/src/main.c', 'games/the-sims/c/src/main.c', 'games/sonic-advance/README.md']) {
    assert.deepEqual(started(file), ['light: check', 'site: build'], file);
  }
  // a Game Boy Advance game's proofs by the same bytes, and those of a game whose console nothing says (#2751)
  for (const file of ['games/sonic-advance/c/src/main.c', 'games/sonic-advance/c/proof/addresses.json', 'games/sonic-advance/proof/results/title.json', 'games/a-game-with-no-entry/src/main.c']) {
    assert.deepEqual(started(file), ['light: check', 'site: build', 'proofs: test:rebuilt-proofs'], file);
  }
  const gba = commands('games/sonic-advance/c/src/main.c', 'games/sonic-advance/proof/results/title.json');
  assert.deepEqual(gba, ['npm run check -- --exclude=launcher', 'npm run build', 'npm run test:rebuilt-proofs']);
  // no console's workflow reads a game
  assert.deepEqual(pulled('games/sonic-advance/c/src/main.c', 'games/mega-man/entry.md', 'public/media/sonic-advance-still.webp'), []);
  assert.deepEqual(merged('games/sonic-advance/c/src/main.c', 'games/mega-man/entry.md', 'public/media/sonic-advance-still.webp'), []);
});

test('every game\'s entry names a console the map knows', () => {
  assert.deepEqual(consolesOfGame('sonic-advance', repo), ['gba']);
  assert.deepEqual(consolesOfGame('mega-man', repo), ['nes']);
  assert.deepEqual(consolesOfGame('the-sims', repo), ['ps2']);
  // every game here names a console the map knows
  for (const game of readdirSync(`${ROOT}games`, { withFileTypes: true }).filter(each => each.isDirectory())) assert.ok(consolesOfGame(game.name, repo), `${game.name}'s platform isn't a console's name`);
  const entry = platform => made({ 'games/new-game/entry.md': `---\ntitle: New\nplatform: ${platform}\nkit: c\n---\n` });
  assert.deepEqual(consolesOfGame('new-game', entry('Game Boy')), ['gb']);
  assert.deepEqual(consolesOfGame('new-game', entry('"Nintendo 64"')), ['n64']);
  assert.equal(consolesOfGame('new-game', entry('A console never made')), null);
  assert.equal(consolesOfGame('gone', entry('NES')), null);
});

test('what every kit in C is built on starts each test that builds a game in C, and a console\'s kit only its own', () => {
  const base = commands('kit/c/kit.c');
  // each console's kit and function check, and the site
  for (const run of ['npm run build', 'npm run test:c-kit', 'npm run test:n64-kit', 'npm run test:ps1-kit', 'npm run test:snes-kit -- --half 2', 'npm run test:real-gb', 'npm run test:twin', 'npm run test:part-tasks -- nes']) assert.ok(base.includes(run), run);
  // and not the compilers' own tests, which build no game on the kit
  for (const run of ['npm run test:ps1-gcc', 'npm run test:ps1-call']) assert.ok(!base.includes(run), run);
  // every console's workflow, once it's on main, and none in the pull request (#2207)
  assert.deepEqual(merged('kit/c/kit.c').sort(), EVERY);
  assert.deepEqual(pulled('kit/c/kit.c'), []);

  assert.deepEqual(partsOf('kit/snes/c/ppu.c'), ['light', 'site', 'snes', 'snes kit']);
  assert.deepEqual(pulled('kit/snes/c/ppu.c'), ['snes-n64.yml']);
  assert.deepEqual(merged('kit/snes/c/ppu.c'), ['snes-n64.yml']);
  assert.deepEqual(pulled('kit/gbc/c/ppu.c'), ['gb.yml']);
  // a kit's docs and license start only the light part and the site's build, as npm run check reads them and no test
  // does: the table of Dreamports' pull request writes kit/gba/README.md, and waited on every Game Boy Advance test (#2443)
  const docs = ['kit/gba/README.md', 'kit/gba/LICENSE', 'kit/gbc/c/README.md', 'kit/gba/notes/pressed-isnt-held.md', 'kit/gba/c/lib/m4a/NOTICE.md', 'kit/a-new-console/README.md'];
  assert.deepEqual(started(...docs), ['light: check', 'site: build']);
  assert.deepEqual(pulled(...docs), []);
  assert.deepEqual(merged(...docs), []);
  // the files the table's pull request writes
  assert.deepEqual(partsOf('docs/STATUS.md', 'docs/progress/shared.gba.svg', 'docs/progress/sonic-advance-c.svg', 'games/sonic-advance/README.md', 'kit/gba/README.md'), ['light', 'site']);
  assert.deepEqual(partsOf('tools/libretro/snes9x.patch'), ['light', 'site', 'snes', 'snes kit']);
  assert.deepEqual(pulled('tools/libretro/pcsx.patch'), ['ps1.yml']);
  // a kit for a console the map doesn't know yet
  assert.equal(partsOf('kit/a-new-console/c/kit.c').length, PARTS.length);
});

test('the site\'s own files start its build and no emulator', () => {
  assert.deepEqual(started('src/pages/index.astro', 'src/styles/site.css'), ['light: check', 'site: build']);
  assert.deepEqual(started('public/media/sonic-advance.av1.mp4', 'worker/index.ts'), ['light: check', 'launcher: test:launcher', 'site: build']);
  assert.deepEqual(workflowsFor(['src/pages/index.astro', 'src/lib/systems.ts'], repo, all), []);
});

test('what decides the tests, and a file nothing knows, start everything', () => {
  for (const file of ['package.json', 'package-lock.json', '.github/workflows/check.yml', '.github/workflows/after-merge.yml', '.github/checks/checks.mjs', '.github/stack/stack.mjs', '.node-version', 'a-new-file-at-the-top', 'tools/test/a-new-program.c', 'tools/a-new-folder/data.bin']) {
    const parts = reach([file]);
    assert.deepEqual(parts.map(({ part }) => part), PARTS.map(({ part }) => part), file);
    assert.deepEqual(parts.map(({ run }) => run), PARTS.map(part => part.commands.map(({ run }) => run).join('\n')), file);
  }
  // and so does a pull request whose files nobody knows, but the parts After merge runs (#2447, #2846)
  assert.equal(partsFor(null, repo, all).parts.length, PARTS.filter(part => !part.afterMerge).length);
  assert.equal(partsFor(null, repo, all, { afterMerge: true }).parts.length, PARTS.filter(part => part.afterMerge || part.onMain).length);
  // a workflow starts on its own file, and not on another's
  assert.deepEqual(pulled('.github/workflows/nes.yml'), ['nes.yml']);
  assert.deepEqual(merged('.github/workflows/nes.yml'), ['nes.yml']);
  assert.deepEqual(merged('package-lock.json').sort(), EVERY);
});

test('a pull request starts a console\'s workflow for the console\'s own files, and main for the shared ones too', () => {
  // what started all nine on Linux, Mac and Windows in every pull request (#2207)
  for (const file of ['kit/c/kit.c', 'kit/c/pause.c', 'tools/lib/c.mjs', 'tools/dp.mjs', 'tools/lib/paths.mjs', 'kit/consoles.js', 'package.json', 'package-lock.json', '.node-version']) {
    assert.deepEqual(pulled(file), [], file);
    assert.deepEqual(merged(file).sort(), file === 'tools/dp.mjs' ? EVERY.filter(name => name !== 'launcher.yml') : EVERY, file);
  }
  // a console's own files start its workflow in the pull request, as before
  for (const [file, workflow] of [['kit/gba/c/video.c', 'gba.yml'], ['tools/gba/windows.mjs', 'gba.yml'], ['tools/test/nes-twin.mjs', 'nes.yml'], ['kit/gamecube/c/floats.c', 'gamecube.yml'], ['tools/libretro/ppsspp.patch', 'psp.yml'], ['tools/libretro/play.patch', 'mac.yml'], ['tools/libretro/melonds.patch', 'nds.yml'], ['kit/ps1/c/cd.c', 'ps1.yml'], ['kit/gbc/c/gb.c', 'gb.yml']]) {
    assert.ok(repo.files.includes(file), file);
    assert.deepEqual(pulled(file), [workflow], file);
    assert.ok(merged(file).includes(workflow), file);
  }
  // another console's tools start a workflow that builds on them only on main
  assert.ok(merged('tools/gba/build.mjs').length > 1);
  assert.deepEqual(pulled('tools/gba/build.mjs'), ['gba.yml']);
  // and nothing starts in a pull request that main wouldn't start
  for (const workflow of all.workflows) for (const file of repo.files) assert.ok(!ownOf(file, workflow, repo) || starts(file, workflow, repo), `${workflow.workflow}: ${file}`);
});

test('what only a build for a computer reads starts only the tests that build one', () => {
  // each entry is a file there, or a name that ends in * and stands for some
  for (const path of COMPUTER_ONLY) assert.ok(repo.files.some(file => computerOnly(file) === path), path);
  for (const file of repo.files.filter(computerOnly)) {
    assert.deepEqual(started(file), ['light: check', 'launcher: test:launcher', 'site: build', 'consoles: test:c-kit'], file);
    assert.deepEqual(pulled(file), [], file);
  }
  // the host's files are all of it, and nothing else of kit/c/ is
  assert.deepEqual(repo.files.filter(file => computerOnly(file) === 'kit/c/host*').sort(), ['kit/c/host-disc.c', 'kit/c/host-disc.h', 'kit/c/host-launcher.c', 'kit/c/host-module.c', 'kit/c/host-module.h', 'kit/c/host-prove.c', 'kit/c/host-prove.h', 'kit/c/host-unpack.c', 'kit/c/host-unpack.h', 'kit/c/host.c', 'kit/c/host.h']);
  for (const file of ['kit/c/pause.c', 'kit/c/disc.c', 'kit/c/kit.c']) assert.equal(computerOnly(file), null, file);
  // and a workflow's paths leave them out with the one name, which matches what GitHub's would
  assert.ok(covers(['kit/c/**', '!kit/c/host*'], 'kit/c/disc.c') && !covers(['kit/c/**', '!kit/c/host*'], 'kit/c/host-disc.c') && covers(['kit/c/**', '!kit/c/host*'], 'kit/c/hosts/a.c'));
  // each test they start builds a game for a computer, and no workflow that builds none starts on main
  const builds = target => [...target.reaches].some(file => file !== 'tools/lib/c.mjs' && (repo.text(file) ?? '').includes('buildNative('));
  assert.ok(builds(all.commands.find(({ run }) => run === 'npm run test:c-kit')));
  for (const workflow of all.workflows) assert.equal(starts('kit/c/native.c', workflow, repo), builds(workflow), workflow.workflow);
  assert.ok(merged('kit/c/native.c').length < EVERY.length);
  // what a game as WebAssembly is built from still starts every emulator's tests
  for (const file of ['kit/c/pause.c', 'kit/c/console.c', 'kit/c/disc.c', 'kit/c/kit.h', 'kit/c/game.js']) {
    assert.ok(repo.files.includes(file), file);
    for (const part of ['site', 'n64 kit', 'consoles', 'snes', 'snes kit', 'functions', 'ps1 kit', 'part tasks', 'ps2', 'game boy']) assert.ok(partsOf(file).includes(part), `${file}: ${part}`);
  }
  // the launcher's own docs stay light, while its C ABI/loader and build scripts trigger launcher.yml on pull requests
  assert.deepEqual(started('launcher/README.md', 'launcher/LICENSE'), ['light: check']);
  assert.deepEqual(pulled('launcher/README.md', 'launcher/LICENSE', 'launcher/module.h', 'launcher/loader.c', 'launcher/gpu.h', 'launcher/gpu.c', 'launcher/test_gpu.c', 'launcher/ed25519.h', 'launcher/ed25519.c', 'launcher/verify.h', 'launcher/verify.c', 'launcher/downloads.h', 'launcher/downloads.c', 'launcher/downloads_ui.h', 'launcher/downloads_ui.c', 'launcher/audio.h', 'launcher/audio.c', 'launcher/test_audio.c', 'launcher/disc_hash.h', 'launcher/disc_hash.c', 'launcher/copies.h', 'launcher/copies.c', 'launcher/profile.h', 'launcher/profile.c', 'launcher/profile_archive.h', 'launcher/profile_archive.c', 'launcher/test_profile.c', 'launcher/test_profile_archive.c', 'launcher/test_downloads.c', 'launcher/theme.h', 'launcher/theme.c', 'launcher/test_theme.c', 'launcher/controls.h', 'launcher/controls.c', 'launcher/controls_ui.h', 'launcher/controls_ui.c', 'launcher/test_controls.c', 'launcher/catalog.h', 'launcher/catalog.c', 'launcher/catalog_ui.h', 'launcher/catalog_ui.c', 'launcher/test_catalog.c', 'launcher/achievements.h', 'launcher/achievements.c', 'launcher/achievements_ui.h', 'launcher/achievements_ui.c', 'launcher/test_achievements.c', 'launcher/settings_ui.h', 'launcher/settings_ui.c', 'launcher/setup_ui.h', 'launcher/setup_ui.c', 'launcher/viewer.h', 'launcher/viewer.c', 'launcher/viewer_ui.h', 'launcher/viewer_ui.c', 'launcher/test_viewer.c', 'launcher/media.h', 'launcher/media.c', 'launcher/mark.h', 'launcher/mark.c', 'launcher/font.h', 'launcher/font.c', 'launcher/monocraft_font.h', 'launcher/systems_icons.h', 'launcher/ui_draw.h', 'launcher/ui_draw.c', 'launcher/labels_bg.h', 'launcher/labels_bg.c', 'launcher/test_ui_primitives.c', 'launcher/tools/gen-ui-assets.mjs', 'launcher/touch_ui.h', 'launcher/touch_ui.c', 'launcher/test_touch.c', 'launcher/test_look.c', 'launcher/test_copies.c', 'launcher/test_handhelds.c', 'launcher/host/host.h', 'launcher/host/gles2.h', 'launcher/host/gles2.c', 'launcher/host/sdl3_gpu.h', 'launcher/host/sdl3_gpu.c', 'launcher/host/sdl3.c', 'launcher/host/vita.c', 'launcher/host/psp.c', 'launcher/host/3ds.c', 'launcher/handhelds/handheld_core.h', 'launcher/handhelds/handheld_core.c', 'launcher/handhelds/build.mjs', 'launcher/main.c', 'launcher/sdl3.mjs', 'launcher/sign.mjs', 'launcher/package.mjs', 'launcher/packaging/icons.mjs', 'launcher/packaging/icon_dump.c', 'launcher/android/build.mjs', 'launcher/android/AndroidManifest.xml', 'launcher/android/DreamportsActivity.java'), ['launcher.yml']);
  assert.deepEqual(merged('launcher/README.md', 'launcher/LICENSE'), []);
  assert.deepEqual(started('launcher/module.h', 'launcher/loader.c', 'launcher/gpu.h', 'launcher/gpu.c', 'launcher/test_gpu.c', 'launcher/ed25519.h', 'launcher/ed25519.c', 'launcher/verify.h', 'launcher/verify.c', 'launcher/downloads.h', 'launcher/downloads.c', 'launcher/downloads_ui.h', 'launcher/downloads_ui.c', 'launcher/audio.h', 'launcher/audio.c', 'launcher/test_audio.c', 'launcher/disc_hash.h', 'launcher/disc_hash.c', 'launcher/copies.h', 'launcher/copies.c', 'launcher/profile.h', 'launcher/profile.c', 'launcher/profile_archive.h', 'launcher/profile_archive.c', 'launcher/test_profile.c', 'launcher/test_profile_archive.c', 'launcher/test_downloads.c', 'launcher/theme.h', 'launcher/theme.c', 'launcher/test_theme.c', 'launcher/controls.h', 'launcher/controls.c', 'launcher/controls_ui.h', 'launcher/controls_ui.c', 'launcher/test_controls.c', 'launcher/catalog.h', 'launcher/catalog.c', 'launcher/catalog_ui.h', 'launcher/catalog_ui.c', 'launcher/test_catalog.c', 'launcher/achievements.h', 'launcher/achievements.c', 'launcher/achievements_ui.h', 'launcher/achievements_ui.c', 'launcher/test_achievements.c', 'launcher/settings_ui.h', 'launcher/settings_ui.c', 'launcher/setup_ui.h', 'launcher/setup_ui.c', 'launcher/viewer.h', 'launcher/viewer.c', 'launcher/viewer_ui.h', 'launcher/viewer_ui.c', 'launcher/test_viewer.c', 'launcher/media.h', 'launcher/media.c', 'launcher/mark.h', 'launcher/mark.c', 'launcher/font.h', 'launcher/font.c', 'launcher/monocraft_font.h', 'launcher/systems_icons.h', 'launcher/ui_draw.h', 'launcher/ui_draw.c', 'launcher/labels_bg.h', 'launcher/labels_bg.c', 'launcher/test_ui_primitives.c', 'launcher/tools/gen-ui-assets.mjs', 'launcher/touch_ui.h', 'launcher/touch_ui.c', 'launcher/test_touch.c', 'launcher/test_look.c', 'launcher/test_copies.c', 'launcher/test_handhelds.c', 'launcher/host/host.h', 'launcher/host/gles2.h', 'launcher/host/gles2.c', 'launcher/host/sdl3_gpu.h', 'launcher/host/sdl3_gpu.c', 'launcher/host/sdl3.c', 'launcher/host/vita.c', 'launcher/host/psp.c', 'launcher/host/3ds.c', 'launcher/handhelds/handheld_core.h', 'launcher/handhelds/handheld_core.c', 'launcher/handhelds/build.mjs', 'launcher/main.c', 'launcher/sdl3.mjs', 'launcher/sign.mjs', 'launcher/package.mjs', 'launcher/packaging/icons.mjs', 'launcher/packaging/icon_dump.c', 'launcher/android/build.mjs', 'launcher/android/AndroidManifest.xml', 'launcher/android/DreamportsActivity.java'), ['light: check', 'launcher: test:launcher', 'site: build', 'consoles: test:c-kit']);
  assert.deepEqual(merged('launcher/module.h', 'launcher/loader.c', 'launcher/gpu.h', 'launcher/gpu.c', 'launcher/test_gpu.c', 'launcher/ed25519.h', 'launcher/ed25519.c', 'launcher/verify.h', 'launcher/verify.c', 'launcher/downloads.h', 'launcher/downloads.c', 'launcher/downloads_ui.h', 'launcher/downloads_ui.c', 'launcher/audio.h', 'launcher/audio.c', 'launcher/test_audio.c', 'launcher/disc_hash.h', 'launcher/disc_hash.c', 'launcher/copies.h', 'launcher/copies.c', 'launcher/profile.h', 'launcher/profile.c', 'launcher/profile_archive.h', 'launcher/profile_archive.c', 'launcher/test_profile.c', 'launcher/test_profile_archive.c', 'launcher/test_downloads.c', 'launcher/theme.h', 'launcher/theme.c', 'launcher/test_theme.c', 'launcher/controls.h', 'launcher/controls.c', 'launcher/controls_ui.h', 'launcher/controls_ui.c', 'launcher/test_controls.c', 'launcher/catalog.h', 'launcher/catalog.c', 'launcher/catalog_ui.h', 'launcher/catalog_ui.c', 'launcher/test_catalog.c', 'launcher/achievements.h', 'launcher/achievements.c', 'launcher/achievements_ui.h', 'launcher/achievements_ui.c', 'launcher/test_achievements.c', 'launcher/settings_ui.h', 'launcher/settings_ui.c', 'launcher/setup_ui.h', 'launcher/setup_ui.c', 'launcher/viewer.h', 'launcher/viewer.c', 'launcher/viewer_ui.h', 'launcher/viewer_ui.c', 'launcher/test_viewer.c', 'launcher/media.h', 'launcher/media.c', 'launcher/mark.h', 'launcher/mark.c', 'launcher/font.h', 'launcher/font.c', 'launcher/monocraft_font.h', 'launcher/systems_icons.h', 'launcher/ui_draw.h', 'launcher/ui_draw.c', 'launcher/labels_bg.h', 'launcher/labels_bg.c', 'launcher/test_ui_primitives.c', 'launcher/tools/gen-ui-assets.mjs', 'launcher/touch_ui.h', 'launcher/touch_ui.c', 'launcher/test_touch.c', 'launcher/test_look.c', 'launcher/test_copies.c', 'launcher/test_handhelds.c', 'launcher/host/host.h', 'launcher/host/gles2.h', 'launcher/host/gles2.c', 'launcher/host/sdl3_gpu.h', 'launcher/host/sdl3_gpu.c', 'launcher/host/sdl3.c', 'launcher/host/vita.c', 'launcher/host/psp.c', 'launcher/host/3ds.c', 'launcher/handhelds/handheld_core.h', 'launcher/handhelds/handheld_core.c', 'launcher/handhelds/build.mjs', 'launcher/main.c', 'launcher/sdl3.mjs', 'launcher/sign.mjs', 'launcher/package.mjs', 'launcher/packaging/icons.mjs', 'launcher/packaging/icon_dump.c', 'launcher/android/build.mjs', 'launcher/android/AndroidManifest.xml', 'launcher/android/DreamportsActivity.java').sort(), ['gba.yml', 'launcher.yml', 'mac.yml']);
});

test('a folder stands for its files beside its docs, so a new file changes no workflow', () => {
  const files = {
    'package.json': '{"scripts":{"test:one":"node tools/test/one.mjs"}}',
    '.github/workflows/gba.yml': 'jobs:\n  one:\n    steps:\n      - run: npm run test:one\n',
    '.github/workflows/check.yml': '',
    'tools/test/one.mjs': 'import \'../lib/c.mjs\';',
    'tools/lib/c.mjs': 'export function buildNative() {}',
    'kit/c/kit.c': '', 'kit/c/kit.h': '', 'kit/c/native.c': '', 'kit/c/README.md': '', 'kit/c/LICENSE': '',
    'kit/gba/c/video.c': '', 'kit/gba/README.md': '', 'kit/nes/c/ppu.c': '',
  };
  const workflow = repository => targets(repository).workflows.find(each => each.workflow === 'gba.yml');
  const first = made(files);
  const paths = pathsOf(workflow(first), first);
  assert.ok(paths.includes('kit/c/**') && !paths.includes('kit/c/kit.c'), paths.join(' '));
  // the docs and the license are left out again, and what only a computer's build reads, as this test builds none
  assert.deepEqual(paths.filter(path => path.startsWith('!')), ['!kit/c/**/*.md', '!kit/c/**/LICENSE', '!kit/c/native.c', '!kit/gba/**/*.md']);
  assert.ok(paths.indexOf('kit/c/**') < paths.indexOf('!kit/c/**/*.md'), 'GitHub reads the last path a file matches');
  for (const [file, covered] of [['kit/c/kit.c', true], ['kit/c/README.md', false], ['kit/c/LICENSE', false], ['kit/c/native.c', false], ['kit/c/deep/notes.md', false], ['kit/gba/c/video.c', true], ['kit/gba/README.md', false], ['kit/nes/c/ppu.c', false], ['docs/HISTORY.md', false]]) assert.equal(covers(paths, file), covered, file);
  // a new header or C file is under the folder already, so the paths are the same
  const second = made({ ...files, 'kit/c/new.h': '', 'kit/c/new.c': '', 'kit/c/NOTES.md': '' });
  assert.deepEqual(pathsOf(workflow(second), second), paths);
  assert.ok(covers(paths, 'kit/c/new.h') && !covers(paths, 'kit/c/NOTES.md'));
  // a pull request's paths are the console's own alone
  assert.deepEqual(pathsOf(workflow(first), first, ownOf), ['.github/workflows/gba.yml', 'kit/gba/**', '!kit/gba/**/*.md']);
  // and here, where every workflow had each file of kit/c/ by name
  for (const each of all.workflows) {
    const main = pathsOf(each, repo);
    assert.ok(main.includes('kit/c/**') && !main.some(path => /^kit\/c\/[^*]/.test(path)), each.workflow);
  }
});

test('the light part is in every answer, so Check always has a job to wait for', () => {
  for (const changed of [[], ['docs/STATUS.md'], ['kit/c/kit.c'], null]) assert.deepEqual(partsFor(changed, repo, all).parts[0], { part: 'light', run: 'npm run check -- --exclude=launcher' });
  assert.deepEqual(reach(['kit/gba/c/clock.c']).find(({ part }) => part === 'part tasks'), { part: 'part tasks', minutes: 45, run: 'npm run test:part-tasks -- gba' });
  // the consoles part's commands one after another take near 15 minutes since the kits' programs for a computer (#2246)
  assert.equal(reach(['kit/gba/c/clock.c']).find(({ part }) => part === 'consoles').minutes, 25);
  // test:ps1-kit and test:ps1-parts together exceed 15 minutes under runner variance (#2326)
  assert.equal(reach(['tools/lib/c.mjs']).find(({ part }) => part === 'ps1 kit').minutes, 25);
});

test('a pull request waits for no slow part, and After merge runs slow parts plus launcher on non-doc pushes (#2447, #2846)', () => {
  const slow = PARTS.filter(part => part.afterMerge).map(({ part }) => part);
  const onMain = PARTS.filter(part => part.onMain).map(({ part }) => part);
  const afterAll = PARTS.filter(part => part.afterMerge || part.onMain).map(({ part }) => part);
  // the four that took 10 to 31 minutes on #2444, when every other part took 8 or less
  assert.deepEqual(slow, ['consoles', 'snes kit', 'ps1 kit', 'part tasks']);
  assert.deepEqual(onMain, ['launcher']);
  for (const changed of [[], ['docs/STATUS.md'], ['kit/gba/c/clock.c'], ['kit/c/kit.c'], ['.github/checks/checks.mjs'], null]) {
    const pull = partsFor(changed, repo, all).parts.map(({ part }) => part);
    const later = partsFor(changed, repo, all, { afterMerge: true }).parts.map(({ part }) => part);
    assert.deepEqual(pull.filter(part => slow.includes(part)), [], String(changed));
    assert.deepEqual(later.filter(part => !afterAll.includes(part)), [], String(changed));
    // when nobody knows what changed, every part runs in one or the other
    if (changed === null) assert.deepEqual([...new Set([...pull, ...later])].sort(), PARTS.map(({ part }) => part).sort());
  }
  // a change to the Game Boy Advance's kit runs launcher, consoles and part tasks after the merge, and never light
  assert.deepEqual(partsFor(['kit/gba/c/clock.c'], repo, all, { afterMerge: true }).parts.map(({ part }) => part), ['launcher', 'consoles', 'part tasks']);
  // a non-doc push that skipped launcher on the pull request still runs launcher in After merge
  assert.deepEqual(partsFor(['games/the-sims/c/src/x.c'], repo, all).parts.map(({ part }) => part), ['light', 'site']);
  assert.deepEqual(partsFor(['games/the-sims/c/src/x.c'], repo, all, { afterMerge: true }).parts.map(({ part }) => part), ['launcher']);
  assert.deepEqual(partsFor(null, repo, all, { afterMerge: true }).parts.map(({ part }) => part), afterAll);
  // docs and licenses reach none of them, so a push of docs starts no test after the merge
  assert.deepEqual(partsFor(['docs/STATUS.md', 'kit/gba/README.md', 'games/sonic-advance/README.md', 'launcher/LICENSE'], repo, all, { afterMerge: true }).parts, []);
});

test('After merge runs Check\'s own test steps, on main, every week and by hand', () => {
  const check = parse(repo.text('.github/workflows/check.yml')).jobs.tests;
  const after = parse(repo.text('.github/workflows/after-merge.yml'));
  assert.deepEqual(after.on.push, { branches: ['main'] });
  assert.ok(after.on.schedule?.length && 'workflow_dispatch' in after.on);
  assert.deepEqual(Object.keys(after.on).sort(), ['push', 'schedule', 'workflow_dispatch']);
  const { parts, tests } = after.jobs;
  assert.deepEqual(parts.steps.slice(1).map(step => step.run), ['node .github/checks/checks.mjs --after-merge']);
  assert.equal(parts.steps[1].id, 'parts');
  assert.equal(parts.outputs.parts, '${{ steps.parts.outputs.parts }}');
  assert.equal(tests.needs, 'parts');
  assert.equal(tests.if, 'needs.parts.outputs.parts != \'[]\'');
  // the same steps, runner, time and matrix as Check's, so the two can't drift apart
  for (const key of ['runs-on', 'timeout-minutes', 'strategy', 'steps']) assert.deepEqual(tests[key], check[key], key);
  assert.equal(after.concurrency['cancel-in-progress'], false);
});

test('nothing a test\'s script reaches escapes that test', () => {
  for (const target of [...all.commands, ...all.workflows]) {
    const name = target.run ?? target.workflow;
    for (const file of target.reaches) assert.ok(starts(file, target, repo), `${name} reaches ${file}, and a change to it doesn't start it`);
  }
  // the scripts are read as they import: a test of the function check reaches its console's check and the tools it starts
  const twin = all.commands.find(({ run }) => run === 'npm run test:nes-twin').reaches;
  for (const file of ['tools/test/nes-twin.mjs', 'tools/test/made-up-nes.mjs', 'tools/nes/twin.mjs', 'tools/dp.mjs', 'tools/twin.mjs', 'tools/lib/taking.mjs', 'kit/consoles.js']) assert.ok(twin.has(file), file);
  assert.ok(!twin.has('tools/readme.mjs') && !twin.has('tools/help.mjs'));
});

test('a script reaches what it imports, the scripts it names as text, and the tools it starts by name', () => {
  const files = {
    'tools/dp.mjs': 'const TOOLS = {\n  prove: \'Plays\',\n  help: \'Prints\',\n  ready: \'Everything\',\n};\nconst { run } = await import(`./${tool}.mjs`);\nimport(\'./lib/taking.mjs\');',
    'tools/prove.mjs': 'import { a } from \'./lib/a.mjs\';\nconst CHECKS = { gba: \'./gba/twin.mjs\' };',
    'tools/ready.mjs': 'spawn(node, [join(REPO, \'tools\', \'dp.mjs\'), \'help\']);',
    'tools/help.mjs': '',
    'tools/lib/a.mjs': 'export { b } from "../lib/b.mjs";\nnew Worker(new URL(\'./worker.mjs\', import.meta.url));',
    'tools/lib/b.mjs': '',
    'tools/lib/taking.mjs': '',
    'tools/lib/worker.mjs': '',
    'tools/gba/twin.mjs': '',
    'tools/test/one.mjs': 'import \'./made-up.mjs\';\nconst dp = (...args) => spawnSync(node, [join(REPO, \'tools\', \'dp.mjs\'), ...args]);\ndp(\'prove\', game);',
    'tools/test/made-up.mjs': 'await import(`./parts/${id}.mjs`);',
    'tools/test/parts/gba.mjs': '',
    'tools/test/parts/nes.mjs': '',
    'tools/test/parts/notes.txt': '',
    'tools/test/two.mjs': 'import \'../lib/b.mjs\';\nimport \'../lib/gone.mjs\';',
  };
  const repository = made(files);
  assert.deepEqual([...named('tools/lib/a.mjs', files['tools/lib/a.mjs'], repository.files)].sort(), ['tools/lib/b.mjs', 'tools/lib/worker.mjs']);
  assert.deepEqual([...named('tools/test/made-up.mjs', files['tools/test/made-up.mjs'], repository.files)].sort(), ['tools/test/parts/gba.mjs', 'tools/test/parts/nes.mjs']);
  // the tool asked for, and never every tool there is
  assert.deepEqual([...named('tools/dp.mjs', files['tools/dp.mjs'], repository.files)], ['tools/lib/taking.mjs']);
  assert.deepEqual(toolsStarted(new Set(['tools/test/one.mjs', 'tools/dp.mjs']), repository), ['tools/prove.mjs']);
  // prove, and nothing of ready, which the test never starts
  assert.deepEqual([...reached(['tools/test/one.mjs'], repository)].sort(), ['tools/dp.mjs', 'tools/gba/twin.mjs', 'tools/lib/a.mjs', 'tools/lib/b.mjs', 'tools/lib/taking.mjs', 'tools/lib/worker.mjs', 'tools/prove.mjs', 'tools/test/made-up.mjs', 'tools/test/one.mjs', 'tools/test/parts/gba.mjs', 'tools/test/parts/nes.mjs']);
  // a tool that starts the tools starts the ones it names
  assert.deepEqual([...reached(['tools/ready.mjs'], repository)].sort(), ['tools/dp.mjs', 'tools/help.mjs', 'tools/lib/taking.mjs', 'tools/ready.mjs']);
  // a file that is imported and isn't there stays, so taking it away starts the test
  assert.ok(reached(['tools/test/two.mjs'], repository).has('tools/lib/gone.mjs'));
});

test('each console owns its kit, its tools, its tests and its emulator\'s patch', () => {
  assert.deepEqual(consolesOwning('kit/gba/c/clock.c'), ['gba']);
  assert.deepEqual(consolesOwning('kit/gbc/c/kit.c'), ['gb', 'gbc']);
  assert.deepEqual(consolesOwning('tools/gbc/sm83.mjs'), ['gb', 'gbc']);
  assert.deepEqual(consolesOwning('tools/test/gb-twin/twins.c'), ['gb', 'gbc']);
  assert.deepEqual(consolesOwning('tools/test/gba-same.mjs'), ['gba']);
  assert.deepEqual(consolesOwning('tools/test/made-up-gb.c'), ['gb', 'gbc']);
  assert.deepEqual(consolesOwning('tools/test/made-up-gamecube-rel.mjs'), ['gamecube']);
  assert.deepEqual(consolesOwning('tools/test/made-up-game.mjs'), []);
  assert.deepEqual(consolesOwning('tools/test/ps1-kit/program.c'), ['ps1']);
  assert.deepEqual(consolesOwning('tools/test/ps2-frames.c'), ['ps2']);
  assert.deepEqual(consolesOwning('tools/test/real-ps2.mjs'), ['ps2']);
  assert.deepEqual(consolesOwning('tools/test/real-console.mjs'), []);
  assert.deepEqual(consolesOwning('tools/test/part-tasks/n64.mjs'), ['n64']);
  assert.deepEqual(consolesOwning('tools/test/part-tasks/n64/twins.c'), ['n64']);
  assert.deepEqual(consolesOwning('tools/test/part-tasks/nes.mjs'), ['nes']);
  assert.deepEqual(consolesOwning('tools/libretro/parallel-n64.patch'), ['n64']);
  assert.deepEqual(consolesOwning('public/systems/nds.svg'), ['nds']);
  assert.deepEqual(consolesOwning('tools/lib/c.mjs'), []);
  // every patch there is has its console, and every console named is one
  const patches = repo.files.map(file => /^tools\/libretro\/([^/]+)\.patch$/.exec(file)?.[1]).filter(Boolean);
  assert.deepEqual(patches.sort(), Object.keys(PATCHES).sort());
  for (const id of [...Object.values(PATCHES).flat(), ...Object.values(WORKFLOWS).flatMap(({ of }) => of), ...PARTS.flatMap(part => part.commands.flatMap(command => command.of ?? []))]) assert.ok(IDS.includes(id) && CONSOLES[id], id);
  // and every file that reads beside its imports is a file
  for (const reader of [...Object.keys(BUILT), ...Object.keys(SERVED)]) assert.ok(repo.files.includes(reader), reader);
});

test('every command of Check is a script, once, and every test script runs somewhere', () => {
  const runs = PARTS.flatMap(part => part.commands.map(({ run }) => run));
  assert.equal(new Set(runs).size, runs.length);
  assert.equal(new Set(PARTS.map(({ part }) => part)).size, PARTS.length);
  for (const run of runs) assert.ok(scripts[scriptOf(run)], `${run} isn't a script of package.json`);
  // a test nobody starts proves nothing: each is in Check or in a workflow
  const workflows = readdirSync(`${ROOT}.github/workflows`).map(name => readFileSync(`${ROOT}.github/workflows/${name}`, 'utf8')).join('\n');
  const nowhere = Object.keys(scripts).filter(script => script.startsWith('test:') && !runs.some(run => scriptOf(run) === script) && !workflows.includes(`npm run ${script}`));
  // npm run test:big-copy needs a browser of each kind, and is run by hand (tools/README.md)
  assert.deepEqual(nowhere, ['test:big-copy']);
});

test('every console workflow has the paths the map gives it', () => {
  const stale = stalePaths(repo, all).map(({ file }) => file);
  assert.deepEqual(stale, [], `node .github/checks/checks.mjs --write writes them: ${stale.join(', ')}`);
  for (const workflow of all.workflows) {
    const file = `.github/workflows/${workflow.workflow}`;
    const on = parse(repo.text(file)).on;
    const main = pathsOf(workflow, repo), pull = pathsOf(workflow, repo, ownOf);
    // the console's own files on a pull request, and everything it reaches on main (#2207)
    assert.deepEqual(on.pull_request.paths, pull, workflow.workflow);
    assert.deepEqual(on.push.paths, main, workflow.workflow);
    assert.deepEqual(on.push.branches, ['main'], workflow.workflow);
    // and it still runs every week and by hand, which nothing here narrows
    assert.ok(on.schedule?.length && 'workflow_dispatch' in on, workflow.workflow);
    assert.ok(main.includes(file) && main.includes('package.json') && pull.includes(file));
    for (const shared of ['package.json', 'package-lock.json', 'kit/c/**', 'kit/consoles.js', 'tools/dp.mjs', 'tools/lib/c.mjs', 'tools/lib/paths.mjs']) assert.ok(!pull.includes(shared), `${workflow.workflow}: ${shared}`);
    // what a pull request leaves out again is only the docs of what the workflow owns: its launcher's, or a kit's (#2443)
    const ownDocs = path => workflow.owns?.some(own => path.startsWith(`!${own}`)) || /^!kit\/[^/]+\/\*\*\/(?:\*\.md|LICENSE)$/.test(path);
    assert.ok(pull.every(path => (!path.startsWith('!') || ownDocs(path)) && !path.startsWith('kit/c/') && !path.startsWith('tools/lib/')), workflow.workflow);
    assert.ok(pull.length < main.length, workflow.workflow);
    for (const paths of [main, pull]) {
      assert.ok(paths.every(path => !path.startsWith('games/') && !path.endsWith('.test.mjs')), workflow.workflow);
      assert.ok(!paths.includes('tools/**') && !paths.includes('tools/lib/**') && !paths.includes('tools/readme.mjs'), workflow.workflow);
      // a path that leaves files out again comes after every path that takes them in
      assert.ok(paths.findLastIndex(path => !path.startsWith('!')) < (paths.findIndex(path => path.startsWith('!')) + 1 || paths.length), workflow.workflow);
    }
    // every file that starts it is under its paths, and no other
    for (const each of repo.files) {
      assert.equal(covers(main, each), starts(each, workflow, repo), `${workflow.workflow} on main: ${each}`);
      assert.equal(covers(pull, each), ownOf(each, workflow, repo), `${workflow.workflow} on a pull request: ${each}`);
    }
  }
  // every workflow that tests on Mac or Windows is in the map
  const heavy = readdirSync(`${ROOT}.github/workflows`).filter(name => /runs-on: .*(macos|windows|matrix)/.test(readFileSync(`${ROOT}.github/workflows/${name}`, 'utf8')));
  assert.deepEqual(heavy.filter(name => !WORKFLOWS[name]), []);
});

test('a workflow\'s paths are written where they were, a pull request\'s and main\'s each in its place', () => {
  const text = 'on:\n  pull_request:\n    paths:\n      - \'tools/**\'\n      - \'!tools/**/*.md\'\n  push:\n    branches: [main]\n    paths:\n      - \'tools/**\'\n  schedule:\n    - cron: \'1 2 * * 3\'\njobs:\n  one:\n    steps:\n      - run: echo\n';
  const fresh = withPaths(text, ['kit/gba/**'], ['kit/c/**', 'kit/gba/**', 'tools/twin.mjs', '!kit/c/**/*.md']);
  assert.deepEqual(parse(fresh).on.pull_request.paths, ['kit/gba/**']);
  assert.deepEqual(parse(fresh).on.push, { branches: ['main'], paths: ['kit/c/**', 'kit/gba/**', 'tools/twin.mjs', '!kit/c/**/*.md'] });
  assert.deepEqual(parse(fresh).on.schedule, parse(text).on.schedule);
  assert.deepEqual(parse(fresh).jobs, parse(text).jobs);
  assert.equal(withPaths(fresh, ['kit/gba/**'], ['kit/c/**', 'kit/gba/**', 'tools/twin.mjs', '!kit/c/**/*.md']), fresh);
  // one list alone goes to both
  assert.deepEqual(parse(withPaths(text, ['a.mjs'])).on.push.paths, parse(withPaths(text, ['a.mjs'])).on.pull_request.paths);
});

test('Check takes its parts from the map, after Stack, and its last job waits for them', () => {
  const workflow = parse(repo.text('.github/workflows/check.yml'));
  assert.deepEqual(Object.keys(workflow.on), ['pull_request']);
  assert.equal(workflow.on.pull_request, null, 'Check starts on every pull request, as main requires its last job');
  const { parts, tests, check } = workflow.jobs;
  // only once Stack lets the pull request through, with the whole repository to read and a token that can only read
  assert.equal(parts.needs, 'stack');
  assert.deepEqual(parts.permissions, { contents: 'read', 'pull-requests': 'read' });
  assert.equal(parts.steps[0].with['sparse-checkout'], undefined);
  assert.equal(parts.steps[0].with['persist-credentials'], false);
  assert.deepEqual(parts.steps.slice(1).map(step => step.run), ['node .github/checks/checks.mjs']);
  assert.equal(parts.steps[1].id, 'parts');
  assert.equal(parts.outputs.parts, '${{ steps.parts.outputs.parts }}');
  assert.deepEqual(tests.needs, ['stack', 'parts']);
  assert.equal(tests.strategy.matrix.include, '${{ fromJSON(needs.parts.outputs.parts) }}');
  assert.equal(tests.strategy['fail-fast'], false);
  assert.ok(tests.steps.some(step => step.run === '${{ matrix.run }}'));
  // the required job is never skipped, and fails when the parts couldn't be chosen or any that started failed
  assert.deepEqual(check.needs, ['stack', 'parts', 'tests', 'credit']);
  assert.equal(check.if, 'always()');
  assert.equal(check.name, 'Check');
  const last = check.steps.at(-1);
  assert.equal(last.env.PARTS, '${{ needs.parts.result }}');
  assert.ok(last.run.includes('test "$STACK" = success && test "$PARTS" = success && test "$RESULT" = success && test "$CREDIT" = success'));
});

test('the light part alone has the main it would merge into, so proofs --check says there when a proof main has was lost (#2719)', () => {
  const { steps } = parse(repo.text('.github/workflows/check.yml')).jobs.tests;
  const [checkout, names] = steps;
  assert.deepEqual(checkout.with, { 'persist-credentials': false, 'fetch-depth': '${{ matrix.part == \'light\' && 2 || 1 }}' });
  assert.deepEqual(names, { if: 'matrix.part == \'light\'', env: { BASE: '${{ github.base_ref }}' }, run: 'git update-ref "refs/remotes/origin/$BASE" HEAD^1' });
  assert.ok(steps.findIndex(step => step.run === '${{ matrix.run }}') > 1);
  // in a folder as deep as the job's, of a pull request main went on without, those two leave main where the tools look
  // for it, with the merge base they ask git for
  const folder = mkdtempSync(join(tmpdir(), 'dp-light-')), origin = join(folder, 'origin'), job = join(folder, 'job');
  const git = (cwd, ...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
  try {
    mkdirSync(origin);
    git(origin, 'init', '-q', '-b', 'main');
    for (const [name, value] of [['user.name', 'Test'], ['user.email', '1+test@users.noreply.github.com'], ['core.autocrlf', 'false'], ['core.hooksPath', '.git/hooks'], ['commit.gpgsign', 'false']]) git(origin, 'config', name, value);
    const commit = (file, text) => { writeFileSync(join(origin, file), text); git(origin, 'add', file); git(origin, 'commit', '-qm', file); };
    commit('proofs', 'as the branch found it');
    git(origin, 'switch', '-qc', 'branch');
    commit('branch', 'its own');
    git(origin, 'switch', '-q', 'main');
    commit('proofs', 'as main has it');
    const main = git(origin, 'rev-parse', 'HEAD');
    git(origin, 'switch', '-q', '--detach');
    git(origin, 'merge', '-q', '--no-ff', '-m', 'merge', 'branch');
    git(origin, 'update-ref', 'refs/pull/1/merge', 'HEAD');
    git(origin, 'switch', '-q', 'main');
    mkdirSync(job);
    git(job, 'init', '-q');
    git(job, 'remote', 'add', 'origin', pathToFileURL(origin).href);
    git(job, 'fetch', '-q', '--no-tags', '--depth=2', 'origin', '+refs/pull/1/merge:refs/remotes/pull/1/merge');
    git(job, 'checkout', '-q', '--detach', 'refs/remotes/pull/1/merge');
    git(job, ...names.run.replaceAll('"', '').replace('$BASE', 'main').split(' ').slice(1));
    assert.equal(git(job, 'rev-parse', '--is-shallow-repository'), 'true');
    assert.equal(git(job, 'merge-base', 'HEAD', 'refs/remotes/origin/main'), main);
    assert.equal(git(job, 'show', `${main}:proofs`), 'as main has it');
  } finally {
    rmSync(folder, { recursive: true, force: true });
  }
});

test('unit.mjs selects by prefix and exact path, works with split launcher-module files, and errors on unknown names (#2846)', () => {
  const sample = [
    '.github/checks/test.mjs',
    'tools/test/at-once.test.mjs',
    'tools/test/launcher-android.test.mjs',
    'tools/test/launcher-module-abi.test.mjs',
    'tools/test/launcher-module-sync.test.mjs',
    'tools/test/launcher-tokens.test.mjs',
  ];
  assert.deepEqual(selectUnitTests(sample, { only: ['launcher'] }), [
    'tools/test/launcher-android.test.mjs',
    'tools/test/launcher-module-abi.test.mjs',
    'tools/test/launcher-module-sync.test.mjs',
    'tools/test/launcher-tokens.test.mjs',
  ]);
  assert.deepEqual(selectUnitTests(sample, { only: ['launcher-module'] }), [
    'tools/test/launcher-module-abi.test.mjs',
    'tools/test/launcher-module-sync.test.mjs',
  ]);
  // and a file named by the start alone
  assert.equal(matchesUnit('tools/test/launcher-module.test.mjs', 'launcher-module'), true);
  assert.equal(matchesUnit('tools/test/launcher-module.test.mjs', 'launcher'), true);
  assert.equal(matchesUnit('tools/test/launcher-shared.mjs', 'launcher'), false);
  assert.deepEqual(selectUnitTests(sample, { exclude: ['launcher'] }), [
    '.github/checks/test.mjs',
    'tools/test/at-once.test.mjs',
  ]);
  assert.deepEqual(selectUnitTests(sample, { exclude: ['tools/test/launcher-tokens.test.mjs'] }).includes('tools/test/launcher-tokens.test.mjs'), false);
  assert.throws(() => selectUnitTests(sample, { only: ['does-not-exist'] }), /matched no unit test/);
  assert.throws(() => selectUnitTests(sample, { exclude: ['does-not-exist'] }), /matched no unit test/);
  assert.throws(() => selectUnitTests(sample, { only: ['launcher'], exclude: ['launcher'] }), /No unit tests left/);
  // CLI rejects an unknown selector instead of passing with zero tests
  for (const flag of ['--only=does-not-exist', '--exclude=does-not-exist', '--only=', '--exclude=']) {
    let failed = false;
    try {
      execFileSync(process.execPath, [join(ROOT, 'tools/test/unit.mjs'), flag], { cwd: ROOT, stdio: 'pipe' });
    } catch {
      failed = true;
    }
    assert.equal(failed, true, `unit.mjs ${flag} must fail`);
  }
});

test('the launcher part starts only on files the launcher tests read, build or start (#2846)', () => {
  const launcherTarget = all.commands.find(command => command.launcher);
  assert.ok(launcherTarget, 'launcher part exists');
  assert.equal(launcherTarget.run, 'npm run test:launcher');
  for (const file of [
    'worker/index.ts',
    'public/media/x.mp4',
    'kit/c/host-launcher.c',
    'src/scripts/label-rows.mjs',
    'games/sonic-advance/entry.md',
    'launcher/x.c',
    'tools/test/launcher-module-abi.test.mjs',
    'tools/test/launcher-shared.mjs',
    'tools/test/unit.mjs',
    'tools/lib/c.mjs',
    'tools/reports.mjs',
    'src/lib/players.ts',
    'src/styles/tokens.css',
    'games/sonic-battle/c/src/x.c',
    'games/ghosts-n-goblins/proof/parts.json',
    'games/sonic-rush/entry.md',
  ]) {
    assert.equal(starts(file, launcherTarget, repo), true, `${file} should start launcher`);
    assert.ok(partsFor([file], repo, all).parts.some(({ part }) => part === 'launcher'), `${file} in PR parts`);
  }
  for (const file of [
    'games/the-sims/c/src/x.c',
    'games/sonic-advance/c/src/x.c',
    'launcher/README.md',
    'launcher/LICENSE',
    'kit/c/README.md',
    'kit/c/LICENSE',
    'kit/gba/README.md',
    'docs/STATUS.md',
    'tools/test/new-unit.test.mjs',
    'tools/help.mjs',
    'tools/lib/twin-table.mjs',
    'tools/lib/twins.mjs',
    'kit/snes/c/ppu.c',
  ]) {
    assert.equal(starts(file, launcherTarget, repo), false, `${file} should skip launcher`);
    assert.equal(partsFor([file], repo, all).parts.some(({ part }) => part === 'launcher'), false, `${file} skipped in PR parts`);
  }
  // imports are followed all the way and stop at tools/lib/c.mjs and tools/reports.mjs: those two count themselves, what they import does not
  const synthetic = made({
    'package.json': JSON.stringify({ scripts: { 'test:launcher': 'node tools/test/unit.mjs --only=launcher' } }),
    'tools/test/launcher-one.test.mjs': "import './launcher-shared.mjs';\nimport '../reports.mjs';\n",
    'tools/test/launcher-shared.mjs': "import '../lib/c.mjs';\nimport '../lib/direct-helper.mjs';\n",
    'tools/lib/c.mjs': "import './deep-only.mjs';\n",
    'tools/reports.mjs': "import './lib/report-deep.mjs';\n",
    'tools/lib/direct-helper.mjs': "import './second-hop.mjs';\n",
    'tools/lib/second-hop.mjs': '',
    'tools/lib/deep-only.mjs': '',
    'tools/lib/report-deep.mjs': '',
  });
  const got = launcherReaches(synthetic);
  assert.ok(got.has('tools/lib/c.mjs') && got.has('tools/reports.mjs') && got.has('tools/lib/direct-helper.mjs') && got.has('tools/lib/second-hop.mjs'));
  assert.ok(!got.has('tools/lib/deep-only.mjs') && !got.has('tools/lib/report-deep.mjs'));
  assert.ok(LAUNCHER.length > 0);
});

test("a game's compiler, named in its proof/original.json, starts no launcher part, and anything else there does (#2849)", async () => {
  const file = 'games/the-sims/proof/original.json', now = repo.text(file), says = JSON.parse(now);
  const but = change => JSON.stringify({ ...says, ...change });
  assert.equal(onlyCompiler(but({ compiler: { name: 'another' } }), now), true);
  assert.equal(onlyCompiler(but({ compiler: undefined }), now), true, 'the first time a game names one');
  assert.equal(onlyCompiler(but({ sha1: 'another' }), now), false);
  assert.equal(onlyCompiler(but({ compiler: undefined, name: 'another' }), now), false);
  assert.equal(onlyCompiler(but({ new: 1 }), now), false);
  for (const lost of [[null, now], [now, null], ['not JSON', now], ['null', now]]) assert.equal(onlyCompiler(...lost), false, String(lost[0]));

  const partsWith = async (changed, before) => {
    const compilers = await compilersAlone(changed, repo, async () => before);
    return partsFor(changed, repo, all, { compilers }).parts.map(({ part }) => part);
  };
  assert.deepEqual(await partsWith([file, 'games/the-sims/c/src/x.c'], but({ compiler: undefined })), ['light', 'site']);
  assert.deepEqual(await partsWith([file], but({ sha1: 'another' })), ['light', 'launcher', 'site']);
  assert.deepEqual(await partsWith([file], null), ['light', 'launcher', 'site'], "a file GitHub doesn't give");
  // another file that starts the launcher part still does, beside it
  assert.deepEqual(await partsWith([file, 'games/the-sims/entry.md'], but({ compiler: undefined })), ['light', 'launcher', 'site']);
  // and on main it runs all the same, as for every push but docs
  assert.ok(partsFor([file], repo, all, { afterMerge: true, compilers: new Set([file]) }).parts.some(({ part }) => part === 'launcher'));
});

test('every tools/test/*.test.mjs is in either the light part or the launcher part, and light tests stay off launcher/ (#2846)', () => {
  const discovered = unitTests(ROOT);
  const light = selectUnitTests(discovered, { exclude: ['launcher'] });
  const launcher = selectUnitTests(discovered, { only: ['launcher'] });
  const toolTests = discovered.filter(file => file.startsWith('tools/test/'));
  for (const file of toolTests) {
    const inLight = light.includes(file);
    const inLauncher = launcher.includes(file);
    assert.notEqual(inLight, inLauncher, `${file} must be in exactly one of light or launcher`);
  }
  assert.equal(new Set([...light, ...launcher]).size, discovered.length);
  // no light test imports from launcher/ (except the pre-existing gamesAsTheyAre check in port-maps.test.mjs from #2774)
  const lightLauncherImports = [];
  for (const file of light) {
    for (const dep of named(file, repo.text(file) ?? '', repo.files)) {
      if (dep.startsWith('launcher/')) lightLauncherImports.push(`${file} -> ${dep}`);
    }
  }
  assert.deepEqual(lightLauncherImports, ['tools/test/port-maps.test.mjs -> launcher/games-now.mjs']);
});

test('every repository path named by launcher tests, launcher/*.mjs and launcher C headers starts the launcher part (#2846)', () => {
  const launcherTarget = all.commands.find(command => command.launcher);
  const doc = file => file.endsWith('.md') || posix.basename(file) === 'LICENSE';
  const checkNamedPath = (from, rel) => {
    const clean = posix.normalize(rel).replace(/\/+$/, '');
    if (!clean || clean === 'dist' || clean === 'games' || clean.startsWith('.dreamports')) return;
    const gameDir = /^games\/([^/]+)(\/c)?$/.exec(clean);
    if (gameDir) {
      const id = gameDir[1];
      for (const probe of [`games/${id}/entry.md`, `games/${id}/proof/original.json`, ...(gameDir[2] && repo.files.includes(`games/${id}/c/proof/original.json`) ? [`games/${id}/c/proof/original.json`] : [])]) {
        assert.ok(starts(probe, launcherTarget, repo), `${from} names ${clean}, and ${probe} does not start launcher`);
      }
      return;
    }
    const underDir = repo.files.filter(file => file.startsWith(`${clean}/`) && !doc(file));
    if (underDir.length) {
      for (const file of underDir) assert.ok(starts(file, launcherTarget, repo), `${from} names ${clean}/, and ${file} does not start launcher`);
      return;
    }
    assert.ok(starts(clean, launcherTarget, repo), `${from} names ${clean}, which does not start launcher`);
  };

  // scan launcher unit tests, launcher-shared.mjs (when present), top-level launcher/*.mjs, and launcher/**/*.mjs imported by tests
  const importedLauncher = new Set();
  const launcherTests = repo.files.filter(file => /^tools\/test\/launcher-[^/]+\.test\.mjs$/.test(file));
  for (const file of [...launcherTests, ...(repo.files.includes('tools/test/launcher-shared.mjs') ? ['tools/test/launcher-shared.mjs'] : [])]) {
    for (const dep of named(file, repo.text(file) ?? '', repo.files)) if (dep.startsWith('launcher/')) importedLauncher.add(dep);
  }
  const jsToScan = [...new Set([
    ...launcherTests,
    ...(repo.files.includes('tools/test/launcher-shared.mjs') ? ['tools/test/launcher-shared.mjs'] : []),
    ...repo.files.filter(file => /^launcher\/[^/]+\.mjs$/.test(file)),
    ...importedLauncher,
  ])];
  for (const file of jsToScan) {
    const text = repo.text(file) ?? '';
    // join(REPO, 'a', 'b', ...) or join(REPO_ROOT, 'a', 'b', ...)
    for (const [, args] of text.matchAll(/\bjoin\(\s*(?:REPO|REPO_ROOT)\s*,([^)]+)\)/g)) {
      const parts = [];
      for (const raw of args.split(',')) {
        const lit = /^\s*['"]([^'"]+)['"]\s*$/.exec(raw);
        if (!lit) break;
        parts.push(lit[1]);
      }
      if (parts.length) checkNamedPath(file, parts.join('/'));
    }
    // esbuild entryPoints: ['worker/index.ts']
    for (const [, list] of text.matchAll(/\bentryPoints\s*:\s*\[([^\]]+)\]/g)) {
      for (const [, entry] of list.matchAll(/['"]([^'"]+)['"]/g)) {
        if (entry.includes('/')) checkNamedPath(file, entry);
      }
    }
    // generateHandheldSources('<game>', ...)
    for (const [, id] of text.matchAll(/\bgenerateHandheldSources\(\s*['"]([^'"]+)['"]/g)) {
      checkNamedPath(file, `games/${id}`);
      if (consolesOfGame(id, repo)?.includes('gba')) checkNamedPath(file, `games/${id}/c/src`);
    }
  }
  // every game in launcher/parity.mjs's GAMES list
  const parityList = /export const GAMES = \[([^\]]+)\]/s.exec(repo.text('launcher/parity.mjs') ?? '')?.[1] ?? '';
  const parityGames = [...parityList.matchAll(/['"]([^'"]+)['"]/g)].map(([, id]) => id);
  assert.ok(parityGames.length > 0, 'parsed GAMES from launcher/parity.mjs');
  for (const id of parityGames) checkNamedPath('launcher/parity.mjs', `games/${id}`);

  // #include "..." of files outside launcher/ in launcher's own C and headers
  for (const file of repo.files.filter(file => /^launcher\/.*\.(?:c|h)$/.test(file))) {
    const text = repo.text(file) ?? '';
    for (const [, inc] of text.matchAll(/^\s*#\s*include\s*"([^"]+)"/gm)) {
      if (inc.includes('..') || inc.includes('/')) {
        const fromFile = posix.normalize(posix.join(posix.dirname(file), inc));
        if (!fromFile.startsWith('launcher/')) {
          assert.ok(starts(fromFile, launcherTarget, repo), `${file} includes ${inc} (${fromFile}), which does not start launcher`);
          continue;
        }
        const fromLauncher = posix.normalize(posix.join('launcher', inc));
        if (!repo.files.includes(fromFile) && !repo.files.includes(fromLauncher) && repo.files.includes(inc)) {
          assert.ok(starts(inc, launcherTarget, repo), `${file} includes ${inc}, which does not start launcher`);
        }
        continue;
      }
      // a header beside the file, or in launcher/ itself, is found first; one deeper, as host/host.h, isn't, so
      // "host.h" there is kit/c/host.h
      if ([posix.join(posix.dirname(file), inc), `launcher/${inc}`].some(each => repo.files.includes(each))) continue;
      const matches = repo.files.filter(each => !each.startsWith('launcher/') && each.endsWith(`/${inc}`));
      if (!matches.length) continue;
      assert.ok(matches.some(each => starts(each, launcherTarget, repo)), `${file} includes "${inc}" (${matches.join(', ')}), none of which starts launcher`);
      for (const kitHeader of matches.filter(each => each.startsWith('kit/'))) {
        assert.ok(starts(kitHeader, launcherTarget, repo), `${file} includes "${inc}" (${kitHeader}), which does not start launcher`);
      }
    }
  }
});

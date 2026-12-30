// Verifies the native Dreamports launcher, SDL3 provisioning, C ABI handshake, and deterministic headless playback on
// Linux, macOS, and Windows: matches direct-C and wasm2c modules locally and compares hashes across all systems.

import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { MODULE_WAY } from '../../launcher/build.mjs';
import { LAUNCHER_DIR, buildGameModule, buildLauncher, buildModule, buildWasm, cKit, sharedLibExt } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { madeUpGame } from './made-up-game.mjs';

const FRAMES = 60;
const WIDTH = 64;
const HEIGHT = 48;
const BYTES_PER_FRAME = 8 + WIDTH * HEIGHT * 4;
const MADE_UP_SOURCE = join(REPO, 'tools', 'test', 'made-up-game.c');
const REAL_MODULE_FOLDER = join(REPO, 'games', 'ghosts-n-goblins', 'c');

function sha256(bytes) {
  return createHash('sha256').update(bytes).digest('hex');
}

function exeSuffix() {
  return process.platform === 'win32' ? '.exe' : '';
}

function compilerCommand() {
  return process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
}

function compileInspector(work) {
  const out = join(work, `test_loader${exeSuffix()}`);
  const args = [
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
    `-I${LAUNCHER_DIR}`,
    join(LAUNCHER_DIR, 'test_loader.c'),
    join(LAUNCHER_DIR, 'loader.c'),
    join(LAUNCHER_DIR, 'verify.c'),
    join(LAUNCHER_DIR, 'ed25519.c'),
    ...(process.platform === 'linux' ? ['-ldl'] : []),
    '-o', out,
  ];
  execFileSync(compilerCommand(), args, { cwd: REPO, stdio: 'inherit' });
  return out;
}

function parseInspectOutput(stdout) {
  const fields = {};
  for (const line of stdout.trim().split(/\r?\n/)) {
    const eq = line.indexOf('=');
    if (eq > 0 && !(line.slice(0, eq) in fields)) fields[line.slice(0, eq)] = line.slice(eq + 1);
  }
  return fields;
}

function recordingText() {
  const pattern = [0, 1, 2, 16, 17, 64, 128, 129, 8, 4, 32, 0];
  const lines = [];
  for (let i = 0; i < FRAMES; i++) lines.push(String(pattern[i % pattern.length]));
  return `${lines.join('\n')}\n`;
}

function runHeadless(launcher, lib, copyPath, buttonsPath, work, name) {
  const framesOut = join(work, `${name}.frames.bin`);
  const soundOut = join(work, `${name}.sound.bin`);
  const savePath = join(work, `${name}.sav`);
  const copiesStore = join(work, `${name}-copies.txt`);
  const args = [
    lib, copyPath,
    '--allow-unsigned',
    '--headless',
    '--frames', String(FRAMES),
    '--start-point', 'later=37',
    '--save', savePath,
    '--copies-store', copiesStore,
    '--buttons', buttonsPath,
    '--dump', framesOut,
    '--dump-sound', soundOut,
  ];
  const run = spawnSync(launcher, args, {
    cwd: REPO,
    encoding: 'utf8',
    env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
  });
  assert.equal(run.status, 0, `${name} failed (${run.status}):\n${run.stdout}\n${run.stderr}`);
  assert.ok(run.stdout.includes(`frames=${FRAMES} `), `${name} stdout missing frame count:\n${run.stdout}`);

  const frameBytes = readFileSync(framesOut);
  const soundBytes = readFileSync(soundOut);
  assert.equal(frameBytes.length, FRAMES * BYTES_PER_FRAME, `${name} frame byte size mismatch`);
  assert.ok(soundBytes.length > 0 && soundBytes.length % 4 === 0, `${name} sound byte size invalid: ${soundBytes.length}`);

  return {
    frames: FRAMES,
    frameBytes: frameBytes.length,
    framesSha256: sha256(frameBytes),
    soundBytes: soundBytes.length,
    soundSha256: sha256(soundBytes),
  };
}

async function runSuite() {
  const tmpRoot = join(LOCAL, 'tmp');
  mkdirSync(tmpRoot, { recursive: true });
  const work = mkdtempSync(join(tmpRoot, 'launcher-same-'));

  try {
    const ext = sharedLibExt();
    const launcherBin = join(work, `dreamports-launcher${exeSuffix()}`);
    await buildLauncher(launcherBin);
    const inspector = compileInspector(work);

    const realModule = join(work, `ghosts-n-goblins${ext}`);
    await buildGameModule(REAL_MODULE_FOLDER, realModule, { way: MODULE_WAY });
    const inspectOut = execFileSync(inspector, ['--allow-unsigned', '--inspect', realModule], { cwd: REPO, encoding: 'utf8' });
    const realFields = parseInspectOutput(inspectOut);
    assert.equal(realFields.abi, '2');
    assert.equal(realFields.game_id, 'ghosts-n-goblins');
    assert.equal(realFields.console_id, 'nes');
    assert.equal(realFields.build_way, 'module', 'a game is built so that it stops alone, never the launcher with it');

    const { rom } = madeUpGame({ title: 'LAUNCHER SAM', code: 'LSAM', size: 0x400 });
    const palette = [0x0421, 0x7C00, 0x03E0, 0x001F, 0x7FFF, 0x7FE0, 0x7C1F, 0x03FF];
    for (let i = 0; i < palette.length; i++) rom.writeUInt16LE(palette[i], 6 + i * 2);
    const romSha1 = createHash('sha1').update(rom).digest('hex');
    const copyPath = join(work, 'made-up.gba');
    const buttonsPath = join(work, 'buttons.txt');
    writeFileSync(copyPath, rom);
    writeFileSync(buttonsPath, recordingText());

    const kit = cKit('made-up');
    const baseMeta = {
      gameId: 'made-up-launcher',
      title: 'Made Up Launcher',
      consoleId: 'made-up',
      consoleName: 'Made Up',
      screenWidth: WIDTH,
      screenHeight: HEIGHT,
      frameTicks: 1,
      frameClock: 60,
      soundRate: 48000,
      hasTouch: false,
      usesDisc: false,
      buttons: ['a', 'b', 'select', 'start', 'right', 'left', 'up', 'down'],
      copies: [
        {
          id: 'main',
          label: 'Cartridge',
          kind: 'rom',
          required: true,
          maxBytes: rom.length,
          versions: [{ name: 'Made Up Cartridge', sha1: romSha1 }],
        },
      ],
      extras: [],
      hasExtraSet: false,
    };

    const directLib = join(work, `made-up-direct${ext}`);
    await buildModule([...kit.launcherHost.direct, MADE_UP_SOURCE], directLib, {
      folders: kit.folders,
      meta: { ...baseMeta, buildWay: 'direct' },
    });

    const wasmOut = join(work, 'made-up.wasm');
    await buildWasm([MADE_UP_SOURCE, ...kit.sources], wasmOut, kit);
    const moduleLib = join(work, `made-up-module${ext}`);
    await buildModule([...kit.launcherHost.module], moduleLib, {
      folders: kit.folders,
      module: wasmOut,
      meta: { ...baseMeta, buildWay: 'module' },
    });

    const direct = runHeadless(launcherBin, directLib, copyPath, buttonsPath, work, 'direct');
    const module = runHeadless(launcherBin, moduleLib, copyPath, buttonsPath, work, 'module');

    assert.deepEqual(direct, module, 'direct and wasm2c launcher runs produced different pixels or sound');

    return {
      host: { platform: process.platform, arch: process.arch },
      cases: {
        realModule: {
          abi: realFields.abi,
          gameId: realFields.game_id,
          consoleId: realFields.console_id,
          buildWay: realFields.build_way,
          screen: realFields.screen,
          frame: realFields.frame,
          soundRate: realFields.sound_rate,
          buttonCount: realFields.button_count,
          copyCount: realFields.copy_count,
        },
        madeUpRecording: direct,
      },
    };
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
}

function collectJsonFiles(inputs) {
  const files = [];
  for (const input of inputs) {
    const abs = resolve(REPO, input);
    const info = statSync(abs);
    if (info.isDirectory()) {
      for (const name of readdirSync(abs)) if (name.endsWith('.json')) files.push(join(abs, name));
    } else {
      files.push(abs);
    }
  }
  return files.sort();
}

function compareReports(inputs) {
  const files = collectJsonFiles(inputs);
  assert.ok(files.length >= 2, `expected at least 2 launcher reports to compare, got ${files.length}`);
  const parsed = files.map(file => ({ file, data: JSON.parse(readFileSync(file, 'utf8')) }));
  const baseline = parsed[0];
  for (const entry of parsed.slice(1)) {
    assert.deepEqual(
      entry.data.cases,
      baseline.data.cases,
      `launcher output mismatch between ${baseline.file} and ${entry.file}`,
    );
  }
  const rec = baseline.data.cases.madeUpRecording;
  console.log(
    `All ${parsed.length} systems match (${parsed.map(p => `${p.data.host.platform}-${p.data.host.arch}`).join(', ')}): `
    + `${rec.frames} frames pixels=${rec.framesSha256.slice(0, 12)} sound=${rec.soundSha256.slice(0, 12)}`,
  );
}

const args = process.argv.slice(2);
if (args[0] === '--compare') {
  const rest = args.slice(1);
  if (!rest.length) {
    console.error('usage: node tools/test/launcher-same.mjs --compare <report-or-dir>...');
    process.exit(2);
  }
  compareReports(rest);
} else if (args[0] === '--write') {
  const out = args[1];
  if (!out) {
    console.error('usage: node tools/test/launcher-same.mjs --write <file>');
    process.exit(2);
  }
  const report = await runSuite();
  const abs = resolve(REPO, out);
  mkdirSync(dirname(abs), { recursive: true });
  writeFileSync(abs, `${JSON.stringify(report, null, 2)}\n`);
  const rec = report.cases.madeUpRecording;
  console.log(`Wrote ${abs}: frames=${rec.framesSha256.slice(0, 12)} sound=${rec.soundSha256.slice(0, 12)}`);
} else if (args.length === 0) {
  const report = await runSuite();
  const rec = report.cases.madeUpRecording;
  console.log(
    `Launcher verified (${report.host.platform}-${report.host.arch}): `
    + `real=${report.cases.realModule.gameId}@abi${report.cases.realModule.abi} `
    + `frames=${rec.framesSha256.slice(0, 12)} sound=${rec.soundSha256.slice(0, 12)}`,
  );
} else {
  console.error('usage: node tools/test/launcher-same.mjs [--write <file> | --compare <report-or-dir>...]');
  process.exit(2);
}

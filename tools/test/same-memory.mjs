// npm run test:same-memory: the same-memory build (tools/README.md) with a program of the project's own
// (same-memory/cart.c), so it needs nobody's copy of any game. The program is built twice from the same C: as a
// cartridge, with the Game Boy Advance's own compiler, the tools' assembler and the few lines of a linker here, and as
// a Dreamport, on the kit, with its memory at the console's addresses, the table from an address to its twin, and the
// pass that lets its C wait from inside a function. Then prove plays both, the cartridge in mGBA and the Dreamport in
// a browser, and has to find every frame the same, picture and sound, and every byte of the work memory the same after
// every frame. And it has to find a line written wrong: one that shows on the screen, one that only the work memory
// shows, a wait a frame short, a byte written to video memory as if it were any other memory, and a call to a function
// of the cartridge with no C yet, which stops the Dreamport and names it. A function kept and called as plain C, with
// no CODE or CALL, is kept by its address in the cartridge and called as its twin all the same. A function the program
// copies to the fast work memory and calls there is called as its twin too.
//
// Then the same Dreamport is built for the computer from its own module, turned into C by wasm2c (lib/c.mjs), and played
// by the Game Boy Advance's program for a computer: every frame's picture and sound and every byte of the work memory
// after it have to be the module's as WebAssembly, a wait a frame short has to show, and a write outside the game's
// memory and a call to a function with no C have to stop it in the same frame as WebAssembly stops (#2203).
//
// And a whole proof of it plays again only the recordings that run something a step changed, and finds what playing
// every one of them finds (lib/played-before.mjs, #2666): after a function of one recording's is changed, after a value a
// function reads is, once a function a recording stopped for has its C, by its name or by its address, and after the
// page is. A kept result that isn't what the recording plays is found by the one that plays as a check, and none is taken.
//
// The Dreamport is in a folder of its own, games/test-same-memory/, which is removed after.

import { spawnSync, execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { deserialize, serialize } from 'node:v8';
import { gunzipSync, gzipSync } from 'node:zlib';
import { LOCAL, REPO, gameFolder, proofFolder, resultFolder } from '../lib/paths.mjs';
import { startingEntry, startingFiles } from '../lib/new-game.mjs';
import { withBuildTools } from '../gba/build.mjs';
import { buildCompilers, isCompilerBuilt } from '../gba/agbcc.mjs';
import { CARTRIDGE, COMPILER, DATA, compile, link } from './same-memory/cartridge.mjs';
import { buildGame, buildGameNative, nativeWayOf } from '../lib/c.mjs';
import { KEY, firstDifferences, playPage, playProgram } from './c-kit/gba.mjs';
import { provenNow } from './proven.mjs';

const HERE = fileURLToPath(new URL('./same-memory/', import.meta.url));
const GAME = 'test-same-memory', C_GAME = `${GAME}/c`;
const WORK = join(LOCAL, 'test-same-memory');
const COPIES = join(LOCAL, 'copies.json');
const STATUS = join(REPO, 'docs', 'STATUS.md');
const MEDIA = join(REPO, 'public', 'media');
const PROGRESS = join(REPO, 'docs', 'progress');
const KEPT_PLAYS = join(LOCAL, 'proofs', 'recording-cache', GAME);
// the work memory compared: all of the slow one, and the fast one up to where the console's processor keeps its stack,
// as a Dreamport's C keeps its own elsewhere
const WORK_MEMORY = [{ address: '02000000', bytes: 0x40000 }, { address: '03000000', bytes: 0x7E00 }];

const failures = [];
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failures.push(what);
};
const dpWith = (env, ...args) => {
  const { status, stdout, stderr } = spawnSync(process.execPath, [join(REPO, 'tools', 'dp.mjs'), ...args], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 26, env: { ...process.env, ...env } });
  return { status, out: stdout + stderr };
};
const dp = (...args) => dpWith({}, ...args);
// what prove found, or nothing when it ended before it wrote any
const report = () => {
  const file = join(resultFolder(C_GAME, 'buttons'), 'report.json');
  return existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')) : {};
};

function tidy() {
  const kept = readdirSync(MEDIA).filter(file => file.startsWith(GAME)).map(file => join(MEDIA, file));
  for (const path of [gameFolder(GAME), WORK, KEPT_PLAYS, ...['results', 'captures', join('c', 'twins'), join('c', 'functions'), join('c', 'marked')].map(folder => join(LOCAL, folder, GAME)),
    join(PROGRESS, `${GAME}.svg`), join(PROGRESS, `${GAME}-c.svg`), ...kept]) rmSync(path, { recursive: true, force: true });
}

// each frame's buttons, as KEYINPUT has them, from a recording's list of what's held from which frame
function keysOf({ frames, held }) {
  const keys = [];
  for (let f = 0, i = 0, now = 0; f < frames; f++) {
    if (held[i]?.[0] === f) now = held[i++][1].reduce((bits, name) => bits | KEY[name], 0);
    keys.push(now);
  }
  return keys;
}
// The module as the page runs it, in Node, a frame at a time as the program for a computer runs it, with the work
// memory after each frame (c-kit/gba.mjs)
const playModule = (module, rom, keys) => playPage(module, rom, keys, { memory: true });
// The game in `folder` built for this computer as buildGameNative builds it, played by its kit's program for a computer
// with the same buttons, writing every frame's picture, sound and work memory
async function nativeRun(folder, copy, keys, name) {
  const program = await buildGameNative(folder, join(WORK, name));
  return playProgram(program, copy, keys, { work: WORK, name, memory: true });
}

// the Dreamport's copy of the program's C, with one line written another way
const source = readFileSync(join(HERE, 'cart.c'), 'utf8'), header = readFileSync(join(HERE, 'cart.h'), 'utf8');
function writeProgram({ from = null, to = null, inHeader = false } = {}) {
  const src = join(gameFolder(C_GAME), 'src');
  if (from !== null && !(inHeader ? header : source).includes(from)) throw new Error(`The program has no line "${from}" for the test to change.`);
  writeFileSync(join(src, 'cart.c'), from === null || inHeader ? source : source.replace(from, to));
  writeFileSync(join(src, 'cart.h'), from === null || !inHeader ? header : header.replace(from, to));
  writeFileSync(join(src, 'main.c'), readFileSync(join(HERE, 'main.c')));
}

async function main() {
  tidy();
  mkdirSync(WORK, { recursive: true });

  console.log('A program of the project\'s own, built as a cartridge with the console\'s compiler');
  if (!isCompilerBuilt(COMPILER.name)) withBuildTools(console.log, tools => buildCompilers([COMPILER.name], console.log, tools));
  const { rom, names } = link([await compile('cart.c', { here: HERE, work: WORK }), await compile('rom.c', { here: HERE, work: WORK })], { title: 'SAME MEMORY', code: 'SMEM' });
  const copy = join(WORK, 'cart.gba');
  writeFileSync(copy, rom);
  check(rom.length > DATA - CARTRIDGE && names.get('gWave') === DATA, `the cartridge is ${rom.length} bytes, each function where its comment says, and its data at 0x0${DATA.toString(16).toUpperCase()}`);
  check(/VRAM_BYTE\(0x20 /.test(source) && /VRAM_BYTE\(0x10020 /.test(source), 'it writes a byte to video memory, among the background\'s tiles and among the sprites\'');
  check(/CALL\(obj->update\)\(obj\)/.test(source), 'it calls a function through a pointer kept in work memory');
  check(/twice = \(s32\(\*\)\(s32\)\)\(\(u32\)gCode \+ 1\);\s*gTwice = CALL\(twice\)/.test(source), 'and a function it copied to the fast work memory, through a pointer to the copy (#1529)');
  check(/static void Flash[^]*?for \(i = 0; i < 16; i\+\+\) \{[^}]*WaitFrame\(\);/.test(source), 'it waits for the screen from inside a function, in a loop');

  const original = { console: 'gba', name: 'Test Same Memory (World)', title: 'SAME MEMORY', code: 'SMEM', sha1: createHash('sha1').update(rom).digest('hex'), keysAfterVBlank: true, workMemory: WORK_MEMORY };
  mkdirSync(join(proofFolder(GAME), 'recordings'), { recursive: true });
  writeFileSync(join(proofFolder(GAME), 'original.json'), `${JSON.stringify(original, null, 2)}\n`);
  // the cartridge's data by name, as a game's proof gives its names (tools/README.md, Matching the original's bytes)
  const addresses = Object.fromEntries([...names].map(([name, address]) => [name, address.toString(16).toUpperCase().padStart(8, '0')]));
  writeFileSync(join(proofFolder(GAME), 'addresses.json'), `${JSON.stringify({ about: 'Where the test\'s linker put the program\'s data.', addresses }, null, 2)}\n`);
  let run = dp('rom', copy);
  check(run.status === 0 && run.out.includes(GAME), `rom knows the cartridge by its header: ${run.out.trim().split('\n')[1]?.trim()}`);
  run = dp('codemap', GAME);
  check(run.status === 0, `codemap finds its functions: ${run.out.trim().split('\n').at(-1)}`);

  const files = { [join(gameFolder(GAME), 'entry.md')]: startingEntry(GAME, original, { issue: 1453, lead: 'nobody', added: '2026-11-17' }) };
  for (const [file, text] of Object.entries(startingFiles(GAME, original, { language: 'c' }))) files[join(gameFolder(C_GAME), file)] = text;
  for (const [file, text] of Object.entries(files)) {
    mkdirSync(join(file, '..'), { recursive: true });
    writeFileSync(file, text);
  }
  writeProgram();
  // every button the program answers, and Start, whose flash holds everything for sixteen frames
  writeFileSync(join(proofFolder(GAME), 'recordings', 'buttons.json'), `${JSON.stringify({ about: 'Each button the program answers, then none.', frames: 600,
    held: [[0, []], [60, ['RIGHT']], [100, ['DOWN']], [140, ['LEFT', 'UP']], [180, ['A']], [200, []], [220, ['SELECT']], [260, ['B']], [300, []], [340, ['START']], [345, ['B', 'RIGHT']], [400, []], [450, ['A', 'SELECT', 'DOWN']], [520, []]] }, null, 2)}\n`);

  console.log('The same C as a Dreamport, with its memory at the console\'s addresses, next to the cartridge in mGBA');
  const compared = WORK_MEMORY.reduce((sum, { bytes }) => sum + bytes, 0);
  run = dp('prove', C_GAME, 'buttons');
  let found = report();
  check(run.status === 0 && found.matched === 600, `every frame's picture and sound is the same: ${found.matched} of ${found.frames}, ${JSON.stringify(found.firstDifference)}`);
  check(found.memory?.bytes === compared && found.memory.differs.length === 0, `and so are all ${compared.toLocaleString('en-US')} bytes of the work memory after every frame: ${JSON.stringify(found.memory?.firstDifference ?? null)}`);
  check(run.out.includes('bytes of work memory after each'), `prove says so: ${run.out.trim().split('\n').find(line => line.includes('work memory'))?.trim()}`);
  if (run.status) console.log(run.out);
  const module = new WebAssembly.Module(readFileSync(join(gameFolder(C_GAME), 'src', 'game.wasm')));
  check(WebAssembly.Module.imports(module).every(each => each.module === 'dreamports' || (each.module === 'env' && each.name === 'kit_no_twin')), 'the pass that lets it wait leaves nothing for the page to give it but the stop at an address with no twin');
  check(existsSync(join(proofFolder(C_GAME), 'results', 'buttons.json')) && existsSync(join(proofFolder(GAME), 'followed.json')), 'a version with no proof folder yet gets one');
  const { twinsFolder } = await import('../lib/c.mjs');
  const built = await twinsFolder(gameFolder(C_GAME));
  check(built.addressOf('gUnknown_03000040') === 0x03000040 && built.addressOf('gWave') === DATA && built.addressOf('nothing_named') === null, 'the build places a name that is a label at its own address, as match and the function check do, and one the game names at its address');

  // The same Dreamport for a computer, from its own module turned into C by wasm2c (lib/c.mjs, buildGameNative): a game
  // of twins keeps its pointers in 32 bits and its values at the console's addresses, which its C built for a 64-bit
  // computer can't, so it's built from its module. The Game Boy Advance's program for a computer plays it
  // (kit/gba/c/native.c), next to the module as WebAssembly in Node, as the page plays it, and every frame's picture,
  // sound and work memory have to be the same
  if (process.platform === 'win32') console.log('Not tried on Windows: the Dreamport built for the computer from its module (#2203)');
  else {
    console.log('The same Dreamport for a computer, from its module turned into C, next to WebAssembly');
    const folder = gameFolder(C_GAME), module = join(folder, 'src', 'game.wasm');
    check(await nativeWayOf(folder) === 'module', 'a game of twins is built for a computer from its module, as nativeWayOf picks it');
    const keys = keysOf(JSON.parse(readFileSync(join(proofFolder(GAME), 'recordings', 'buttons.json'), 'utf8')));
    const asWasm = playModule(module, rom, keys);
    const native = await nativeRun(folder, copy, keys, 'native');
    const same = firstDifferences(native, asWasm);
    check(native.status === 0 && native.frames === 600 && !same.picture && !same.sound && !same.memory, `built for the computer from its module, all ${native.frames} frames' pictures and sound are the same as WebAssembly's, and every byte of the work memory, ${(native.frames * (0x40000 + 0x8000)).toLocaleString('en-US')} bytes, after each: ${JSON.stringify(same)} ${native.said}`);
    // a wait a frame short is found where it shows, at the flash's end, on the screen and in the memory: frame 354 as
    // the program counts them, from its first step, which is prove's 355, as prove leaves out the console's first frame
    writeProgram({ from: 'for (i = 0; i < 16; i++) {\n    COLOURS[0] = i * 0x0842;', to: 'for (i = 0; i < 15; i++) {\n    COLOURS[0] = i * 0x0842;' });
    const short = firstDifferences(await nativeRun(folder, copy, keys, 'native-short'), asWasm);
    check(short.picture === 354 && short.memory === 354, `built for the computer with a wait a frame short, it differs from WebAssembly's where the flash ends, on the screen and in the work memory: ${JSON.stringify(short)}`);
    // a write outside the module's memory stops the game, in the same frame as WebAssembly stops there
    writeProgram({ from: '  gFrame++;\n', to: '  gFrame++;\n  if (gFrame == 200) *(volatile u32 *)0xFFFFFFF0u = gFrame;\n' });
    const wrote = await nativeRun(folder, copy, keys, 'native-outside'), outside = playModule(module, rom, keys);
    check(wrote.status === 1 && /out-of-bounds/i.test(wrote.said) && outside.stoppedAt !== null && wrote.frames === outside.stoppedAt, `a write outside the game's memory stops it, as WebAssembly stops at frame ${outside.stoppedAt} (${outside.why}), and the computer's at frame ${wrote.frames}: ${wrote.said}`);
    // and a call to a function of the cartridge with no C yet stops it there and names it, as the page does
    writeProgram({ from: '    Flash();', to: '    { void sub_8000800(void); sub_8000800(); }' });
    const called = await nativeRun(folder, copy, keys, 'native-missing'), unwritten = playModule(module, rom, keys);
    check(called.status === 1 && /sub_8000800, which has no code in it yet/.test(called.said) && called.frames === unwritten.stoppedAt, `a call to a function of the cartridge with no C yet stops it at frame ${called.frames}, as WebAssembly at ${unwritten.stoppedAt}, naming it: ${called.said}`);
    // and so does a call through an address kept in memory that has no twin, naming the address (#2244)
    writeProgram({ from: '    Flash();', to: '    CALL((void (*)(void))0x08000901)();' });
    const through = await nativeRun(folder, copy, keys, 'native-no-twin'), untwinned = playModule(module, rom, keys);
    check(through.status === 1 && /0x08000901, which has no code in it yet/.test(through.said) && /0x08000901, which has no code in it yet/.test(untwinned.why ?? '') && through.frames === untwinned.stoppedAt, `a call through an address with no twin stops it at frame ${through.frames}, as WebAssembly at ${untwinned.stoppedAt}, naming the address: ${through.said} / ${untwinned.why}`);
    writeProgram();
    await buildGame(folder);
  }

  console.log('A line of the Dreamport written wrong');
  // a quick round plays a build of its own, with no pass for the waits, on a page of its own (lib/quick-page.js, #2666),
  // and has to say of each what prove says from the game a player gets, which it leaves as it was
  const played = join(gameFolder(C_GAME), 'src', 'game.wasm'), lineOf = (out, words) => out.split('\n').find(line => line.includes(words))?.trim();
  const wrong = async (what, change, expects) => {
    writeProgram(change);
    const left = createHash('sha1').update(readFileSync(played)).digest('hex'), quickly = dp('prove', C_GAME, 'buttons', '--quick');
    const untouched = createHash('sha1').update(readFileSync(played)).digest('hex') === left;
    run = dp('prove', C_GAME, 'buttons');
    found = report();
    const at = found.firstDifference?.frame, held = lineOf(run.out, 'The work memory first differs'), why = found.stopped?.error;
    check(untouched && quickly.status !== 0 && at !== undefined && new RegExp(`frames that differs is frame ${at}\\b`).test(quickly.out) && lineOf(quickly.out, 'The work memory first differs') === held
      && (!why || quickly.out.includes(why)), `--quick stops at the same frame, ${at}, and says the same of it: ${lineOf(quickly.out, 'buttons:')}`);
    if (found.frames !== 600) console.log(run.out);
    check(run.status !== 0 && found.frames === 600 && expects(found), `${what}: ${JSON.stringify({ frame: found.firstDifference?.frame, pixels: found.firstDifference?.pixels, memory: found.memory?.firstDifference && { frame: found.memory.firstDifference.frame, bytes: found.memory.firstDifference.bytes, first: found.memory.firstDifference.first?.address } })}`);
  };
  await wrong('a sprite that goes down two at a time is found as Down is first held, at frame 100, on the screen and in the work memory',
    { from: 'if (gKeys & KEY_DOWN) obj->y++;', to: 'if (gKeys & KEY_DOWN) obj->y += 2;' },
    r => r.firstDifference?.frame === 100 && r.firstDifference.pixels > 0 && r.memory.firstDifference?.frame === 100 && r.memory.firstDifference.first.address === '0x0300002E');
  await wrong('a count nothing shows, kept wrong, is found by the work memory alone, a frame after A is first held, at frame 181',
    { from: 'if ((keys & KEY_A) && !(gKeys & KEY_A)) gPresses++;', to: 'if (keys & KEY_A) gPresses++;' },
    r => r.firstDifference?.frame === 181 && r.firstDifference.pixels === 0 && !r.firstPictureDifference && r.memory.firstDifference?.frame === 181 && r.memory.firstDifference.first.address === '0x03000100' && r.memory.firstDifference.bytes === 1);
  await wrong('a flash that waits a frame short is found as it ends, at frame 355',
    { from: 'for (i = 0; i < 16; i++) {\n    COLOURS[0] = i * 0x0842;', to: 'for (i = 0; i < 15; i++) {\n    COLOURS[0] = i * 0x0842;' },
    r => r.firstDifference?.frame === 355);
  await wrong('a byte written to video memory as to any other memory is found on the screen, at the first frame',
    { from: '#define VRAM_BYTE(at, value) gba_vram_write8(at, value)', to: '#define VRAM_BYTE(at, value) (gba_vram[at] = (value))', inHeader: true },
    r => r.firstDifference?.frame === 0 && r.firstDifference.pixels > 0 && r.memory.differs.length === 0);
  await wrong('a call to a function of the cartridge with no C yet stops the Dreamport there and names it, at frame 340',
    { from: '    Flash();', to: '    { void sub_8000800(void); sub_8000800(); }' },
    r => r.firstDifference?.frame === 340 && /sub_8000800/.test(r.stopped?.error ?? '') && /no code in it yet/.test(r.stopped?.error ?? ''));
  await wrong('a call through an address with no twin stops the Dreamport there and names the address, at frame 340 (#2244)',
    { from: '    Flash();', to: '    CALL((void (*)(void))0x08000901)();' },
    r => r.firstDifference?.frame === 340 && /0x08000901, which has no code in it yet/.test(r.stopped?.error ?? ''));

  console.log('A function kept and called as plain C');
  writeProgram({ from: '#define CODE(function) TWIN_ADDRESS(function)\n#define CALL(pointer) TWIN(pointer)', to: '#define CODE(function) function\n#define CALL(pointer) pointer', inHeader: true });
  run = dp('prove', C_GAME, 'buttons');
  found = report();
  check(run.status === 0 && found.matched === 600 && found.memory?.differs.length === 0, `is kept by its address in the cartridge and called as its twin, as with CODE and CALL, so every frame and its work memory are the same: ${found.matched} of ${found.frames}, ${JSON.stringify(found.memory?.firstDifference ?? null)}`);

  writeProgram();
  run = dp('prove', C_GAME, 'buttons', '--quick');
  check(run.status === 0 && run.out.includes('all 600 frames the same'), 'and the program as it is matches again');

  await whatStands();

  if (process.platform === 'win32') console.log('Not tried on Windows: prove --computer (#2205)');
  else {
    console.log('prove --computer on the same Dreamport built for this computer (#2205)');
    const noBrowser = { CHROME: '/nonexistent-chrome' };
    const cleanOut = resultFolder(C_GAME, 'buttons');
    run = dpWith(noBrowser, 'prove', C_GAME, 'buttons', '--computer');
    found = report();
    check(run.status === 0 && found.matched === 600, `built for this computer, every frame's picture and sound is the same: ${found.matched} of ${found.frames}, ${JSON.stringify(found.firstDifference)}`);
    check(found.memory?.bytes === compared && found.memory.differs.length === 0, `and so are all ${compared.toLocaleString('en-US')} bytes of the work memory after every frame: ${JSON.stringify(found.memory?.firstDifference ?? null)}`);
    check(run.out.includes('bytes of work memory after each'), `prove --computer says so: ${run.out.trim().split('\n').find(line => line.includes('work memory'))?.trim()}`);
    check(existsSync(join(cleanOut, 'clip-start.png')) && existsSync(join(cleanOut, 'dreamport.png')), 'prove --computer keeps clip stills');
    if (run.status) console.log(run.out);

    const hasFfmpeg = spawnSync('ffmpeg', ['-hide_banner', '-encoders'], { encoding: 'utf8' });
    if (hasFfmpeg.status === 0 && /\blibx264\b/.test(hasFfmpeg.stdout)) {
      check(existsSync(join(cleanOut, 'clip.mp4')) && existsSync(join(cleanOut, 'dreamport.mp4')) && found.clip?.bytes > 0 && found.clip.bytes <= 2_000_000, `prove --computer writes MP4 clips with ffmpeg: ${found.clip?.bytes} bytes`);
    }

    const wrongComputer = async (what, change, expects) => {
      writeProgram(change);
      run = dpWith(noBrowser, 'prove', C_GAME, 'buttons', '--computer');
      found = report();
      if (found.frames !== 600) console.log(run.out);
      check(run.status !== 0 && found.frames === 600 && expects(found), `computer: ${what}: ${JSON.stringify({ frame: found.firstDifference?.frame, pixels: found.firstDifference?.pixels, memory: found.memory?.firstDifference && { frame: found.memory.firstDifference.frame, bytes: found.memory.firstDifference.bytes, first: found.memory.firstDifference.first?.address } })}`);
    };
    await wrongComputer('a sprite that goes down two at a time is found at frame 100 on screen and in work memory',
      { from: 'if (gKeys & KEY_DOWN) obj->y++;', to: 'if (gKeys & KEY_DOWN) obj->y += 2;' },
      r => r.firstDifference?.frame === 100 && r.firstDifference.pixels > 0 && r.memory.firstDifference?.frame === 100 && r.memory.firstDifference.first.address === '0x0300002E');
    await wrongComputer('a count nothing shows is found by the work memory alone at frame 181',
      { from: 'if ((keys & KEY_A) && !(gKeys & KEY_A)) gPresses++;', to: 'if (keys & KEY_A) gPresses++;' },
      r => r.firstDifference?.frame === 181 && r.firstDifference.pixels === 0 && !r.firstPictureDifference && r.memory.firstDifference?.frame === 181 && r.memory.firstDifference.first.address === '0x03000100' && r.memory.firstDifference.bytes === 1);
    await wrongComputer('a flash that waits a frame short is found as it ends at frame 355',
      { from: 'for (i = 0; i < 16; i++) {\n    COLOURS[0] = i * 0x0842;', to: 'for (i = 0; i < 15; i++) {\n    COLOURS[0] = i * 0x0842;' },
      r => r.firstDifference?.frame === 355);
    await wrongComputer('a byte written to video memory directly is found at frame 0 with hardware state',
      { from: '#define VRAM_BYTE(at, value) gba_vram_write8(at, value)', to: '#define VRAM_BYTE(at, value) (gba_vram[at] = (value))', inHeader: true },
      r => r.firstDifference?.frame === 0 && r.firstDifference.pixels > 0 && r.memory.differs.length === 0 && r.states?.length > 0);
    await wrongComputer('a call to a function with no C yet stops at frame 340 and names it',
      { from: '    Flash();', to: '    { void sub_8000800(void); sub_8000800(); }' },
      r => r.firstDifference?.frame === 340 && /sub_8000800/.test(r.stopped?.error ?? '') && /no code in it yet/.test(r.stopped?.error ?? ''));
    await wrongComputer('a call through an address with no twin stops at frame 340 and names the address',
      { from: '    Flash();', to: '    CALL((void (*)(void))0x08000901)();' },
      r => r.firstDifference?.frame === 340 && /0x08000901, which has no code in it yet/.test(r.stopped?.error ?? ''));

    // --quick on a broken build stops early
    writeProgram({ from: 'if (gKeys & KEY_DOWN) obj->y++;', to: 'if (gKeys & KEY_DOWN) obj->y += 2;' });
    run = dpWith(noBrowser, 'prove', C_GAME, 'buttons', '--computer', '--quick');
    check(run.status !== 0 && run.out.includes('frame 100'), `--quick --computer stops at the first differing frame: ${run.out.trim().split('\n').at(-1)}`);

    writeProgram();
    run = dpWith(noBrowser, 'prove', C_GAME, 'buttons', '--computer', '--quick');
    check(run.status === 0 && run.out.includes('all 600 frames the same'), 'and --quick --computer passes on the clean build');

    run = dpWith(noBrowser, 'prove', GAME, 'buttons', '--computer');
    check(run.status !== 0 && run.out.includes('in JavaScript'), 'prove --computer refuses a JavaScript-only version clearly');
  }
}

// what a whole proof plays again after a step, and what it finds. The program calls one more function, in a file of its
// own, as Start's flash ends, and a second recording never presses Start, so it never runs that one
async function whatStands() {
  console.log('A whole proof after a step plays the recordings that run what it changed, and no others (#2666)');
  const src = join(gameFolder(C_GAME), 'src'), page = join(src, 'main.js');
  const rowsNow = () => provenNow(C_GAME).recordings;
  const whole = (...asked) => {
    const { status, out } = dp('prove', C_GAME, ...asked), said = /^(?:Reused \d+ |All \d+ recordings run what changed).*$/m.exec(out)?.[0] ?? 'nothing kept';
    return { status, out, reused: Number(/^Reused (\d+) /.exec(said)?.[1] ?? 0), said, rows: rowsNow() };
  };
  // whether playing every recording finds the same
  const asForced = found => {
    const forced = whole('--force');
    return forced.reused === 0 && forced.status === found.status && JSON.stringify(forced.rows) === JSON.stringify(found.rows);
  };
  // the function's file, with `body` in the function and `rest` beside it
  const writeMore = (body, rest = '') => writeFileSync(join(src, 'more.c'), `#include "cart.h"\nu16 gSteps[2] = { 0, 0 };\n${rest}void More(void) { ${body} }\n`);
  const AS_IT_IS = 'gPresses += gSteps[0];';
  writeProgram({ from: '    Flash();', to: '    Flash();\n    { void More(void); More(); }' });
  writeMore(AS_IT_IS);
  writeFileSync(join(proofFolder(GAME), 'recordings', 'arrows.json'), `${JSON.stringify({ about: 'The arrows, and nothing else.', frames: 400, held: [[0, []], [60, ['RIGHT']], [100, ['DOWN']], [160, ['LEFT', 'UP']], [220, []]] }, null, 2)}\n`);

  let found = whole();
  check(found.status === 0 && found.reused === 0 && found.rows.arrows?.matched === 400 && found.rows.buttons?.matched === 600, `the first time, both play and match: ${found.said}`);
  const right = JSON.stringify(found.rows);
  found = whole();
  check(found.status === 0 && found.reused === 2 && JSON.stringify(found.rows) === right && found.out.includes('buttons: all 600 frames the same'), `with nothing changed, neither plays, and it says the same of them: ${found.said}`);

  const changes = async (what, change, expects) => {
    await change();
    found = whole();
    check(found.reused === 1 && expects(found), `${what}: ${found.said} ${JSON.stringify({ buttons: found.rows.buttons.differs[0], stopped: report().stopped?.error })}`);
    check(found.rows.arrows.matched === 400 && asForced(found), 'and playing both again finds the same');
  };
  await changes('a function changed is found by the recording that runs it', () => writeMore(`${AS_IT_IS} gPresses++;`),
    r => r.status !== 0 && / The other runs what changed since: More\.$/.test(r.said) && r.rows.buttons.differs[0]?.[0] > 340);
  await changes('put back, it plays there again', () => writeMore(AS_IT_IS), r => r.status === 0 && JSON.stringify(r.rows) === right);
  await changes('a value the function reads is changed, and none of its code', () => writeFileSync(join(src, 'more.c'), readFileSync(join(src, 'more.c'), 'utf8').replace('{ 0, 0 }', '{ 1, 0 }')),
    r => r.status !== 0 && / The other runs what changed since: More\.$/.test(r.said) && r.rows.buttons.differs[0]?.[0] > 340);
  // a function with no C yet stops the recording that calls it, which stands until the function has some, in a file of its
  // own, declared where the table of twins is
  const writeLater = (comment, declared) => {
    writeFileSync(join(src, 'later.c'), `#include "cart.h"\n${comment}${declared} {}\n`);
    writeFileSync(join(src, 'cart.h'), header.replace(/#endif\s*$/, `${declared};\n#endif\n`));
  };
  const withoutLater = () => {
    rmSync(join(src, 'later.c'));
    writeFileSync(join(src, 'cart.h'), header);
  };
  await changes('a function with no C yet is called by its name', () => writeMore(`${AS_IT_IS} sub_8000900();`, 'void sub_8000900(void);\n'), () => /sub_8000900, which has no code/.test(report().stopped?.error ?? ''));
  found = whole();
  check(found.reused === 2, `and nothing plays while it has none: ${found.said}`);
  await changes('it plays again once the function has its C', () => writeLater('', 'void sub_8000900(void)'), r => report().stopped === undefined && r.rows.buttons.matched === 600);
  withoutLater();
  await changes('one is called by its address', () => writeMore(`${AS_IT_IS} CALL((void (*)(void))0x08000901)();`), () => /0x08000901, which has no code/.test(report().stopped?.error ?? ''));
  await changes('it plays again once the address has a twin', () => writeLater('/** Later, 0x08000900: nothing the cartridge has there. */\n', 'void Later(void)'), r => report().stopped === undefined && r.rows.buttons.matched === 600);
  withoutLater();

  writeMore(AS_IT_IS);
  const before = readFileSync(page, 'utf8');
  whole();
  writeFileSync(page, `${before}\n// a line more\n`);
  found = whole();
  check(found.status === 0 && /^All 2 recordings run what changed .*\/src\/main\.js\.$/.test(found.said), `the page changed, and both play again: ${found.said}`);
  writeFileSync(page, before);
  whole();

  // a kept result that's wrong, as if something it stands by had been left out: on a new build of the game, one
  // recording that runs nothing that changed plays all the same, and what it finds is held to what was kept of it
  const folder = join(KEPT_PLAYS, 'c', 'played', 'recordings', 'arrows'), [newest] = readdirSync(folder).map(name => join(folder, name)).sort((a, b) => statSync(b).mtimeMs - statSync(a).mtimeMs);
  const bytes = readFileSync(newest), from = 4 + bytes.readUInt32LE(0), play = deserialize(gunzipSync(bytes.subarray(from))), wrong = { matched: 399, differs: [[399, 399]] };
  Object.assign(play.found, wrong);
  writeFileSync(newest, Buffer.concat([bytes.subarray(0, from), gzipSync(serialize(play))]));
  const kept = join(proofFolder(C_GAME), 'results', 'arrows.json');
  writeFileSync(kept, `${JSON.stringify({ ...JSON.parse(readFileSync(kept, 'utf8')), ...wrong }, null, 2)}\n`);
  writeMore(`${AS_IT_IS} gPresses += 2;`);
  found = whole();
  check(found.reused === 1 && found.out.includes("arrows doesn't play as its kept result says") && found.rows.arrows.matched === 400 && found.rows.buttons.differs[0]?.[0] > 340, `a kept result that's wrong is found by the one that plays as a check, and none is taken: ${found.out.split('\n').find(line => line.includes('its kept result'))}`);
  check(asForced(found), 'and playing both again finds the same');

  rmSync(join(src, 'more.c'));
  rmSync(join(proofFolder(GAME), 'recordings', 'arrows.json'));
  writeProgram();
  found = whole();
  check(found.status === 0 && found.rows.buttons.matched === 600 && !found.rows.arrows, 'and the program as it is matches again');
}

const kept = { status: readFileSync(STATUS), copies: existsSync(COPIES) ? readFileSync(COPIES) : null };
const untouched = () => execFileSync('git', ['status', '--porcelain', '--', 'docs/STATUS.md', 'docs/progress', 'public/media', 'games'], { cwd: REPO, encoding: 'utf8' });
const dirtyBefore = untouched();
try {
  await main();
} finally {
  tidy();
  writeFileSync(STATUS, kept.status);
  if (kept.copies) writeFileSync(COPIES, kept.copies);
  else rmSync(COPIES, { force: true });
}
check(untouched() === dirtyBefore, 'nothing is left behind');

if (failures.length) {
  console.log(`\n${failures.length} failed.`);
  process.exit(1);
}
console.log('\nAll passed.');
process.exit(0);

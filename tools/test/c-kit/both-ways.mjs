// The kit in C built for the computer it's on, next to the same C as WebAssembly: a game on a console with no kit of
// its own, a game that waits from inside its functions, sums of products to their last bits, a game that overruns its
// stack, and the kits of the Game Boy Advance, the NES, the Game Boy, the Nintendo DS, the PlayStation, the Super
// Nintendo, the PlayStation Portable, the Nintendo 64, the PlayStation 2 and the GameCube, every frame's picture and
// every sound sample the same. test:c-kit runs these among its other checks, and test:c-kit-computer runs them by
// themselves, with no browser, on the chips Check doesn't have (../c-kit-computer.mjs). Everything played is made up:
// nothing from any game is in it.

import { execFileSync, spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { C_BASE, LAUNCHER_DIR, buildLauncher, buildModule, buildNative, buildWasm, cKit, sdl3Flags, sharedLibExt, sharedLibFlags } from '../../lib/c.mjs';
import { fileSource, openDisc } from '../../lib/read-copy.mjs';
import { openDisc as openPageDisc } from '../../../kit/copy/disc.js';
import { startingFiles } from '../../lib/new-game.mjs';
import { CONSOLES } from '../../../kit/consoles.js';
import { PALETTE_AT, RAM, START as NES_START, TIMER, madeUpNes } from '../made-up-nes.mjs';
import { madeUpGb, numbersFor } from '../made-up-gb.mjs';
import { madeUpGame } from '../made-up-game.mjs';
import { TIMER as NDS_TIMER, madeUpNds } from '../made-up-nds.mjs';
import { madeUpNdsBackgrounds } from '../made-up-nds-bg.mjs';
import { madeUpNdsSprites, setupInC } from '../made-up-nds-obj.mjs';
import { madeUpNdsIpc } from '../made-up-nds-ipc.mjs';
import { madeUpNdsIrq } from '../made-up-nds-irq.mjs';
import { madeUpNdsDma } from '../made-up-nds-dma.mjs';
import { madeUpNdsMath } from '../made-up-nds-math.mjs';
import { madeUpNdsCart } from '../made-up-nds-cart.mjs';
import { firstDifferences, playPage, playProgram, samplesOf } from './gba.mjs';
import { SONIC_ADVANCE_TIMING, madeUpSongs, randomCall, randomTimedCall, songsGame } from './songs.mjs';
import { cdFrames, madeUpPs2Disc, madeUpSound, toRaw, writeChd, writeChdV4, writeCso } from '../made-up-disc.mjs';
import { geDreamport, kitDreamport as pspDreamport, mutexDreamport, padRecording as pspPadRecording, syncDreamport, vfpuDreamport } from '../made-up-psp-dreamports.mjs';
import { madeUpPsp } from '../made-up-psp.mjs';
import { madeUpPspGe } from '../made-up-psp-ge.mjs';
import { madeUpPspSync } from '../made-up-psp-sync.mjs';
import { madeUpPspMutex } from '../made-up-psp-mutex.mjs';
import { madeUpPspVfpu } from '../made-up-psp-vfpu.mjs';
import { COLOUR, HDMA, HIRES, MODE7, MODES, MUSIC, PICTURE, RASTER, SPRITES, STATUS, madeUpColourCartridge, madeUpHdmaCartridge, madeUpHiresCartridge, madeUpMode7Cartridge, madeUpModesCartridge, madeUpMusicCartridge, madeUpPictureCartridge, madeUpRasterCartridge, madeUpSpriteCartridge, madeUpStatusCartridge } from '../made-up-snes.mjs';
import { CD_SOUND, SOUND as PS1_SOUND, cdDreamport, cdScript, cdSoundScript, clockDreamport, drawDreamport, gpuDreamport, madeUpCdDisc, madeUpCdSoundDisc, padDreamport, padRecording, soundDreamport } from '../made-up-ps1.mjs';
import { KIT as N64_KIT, KIT_COMMANDS as N64_COMMANDS, LOAD as N64_LOAD, VECTOR_AT as N64_VECTOR_AT, madeUpKitCartridge as madeUpN64Cartridge, madeUpKitMicrocode as madeUpN64Microcode } from '../made-up-n64.mjs';
import { BACKGROUND as PS2_BACKGROUND, BACKGROUND_3D as PS2_BACKGROUND_3D, CORNERS as PS2_CORNERS, CORNER_DEPTH as PS2_CORNER_DEPTH, COS as PS2_COS, DEPTH_ACROSS as PS2_DEPTH_ACROSS, FRAME_PACKET as PS2_FRAME_PACKET, LOAD_AT as PS2_LOAD_AT, MIDDLE as PS2_MIDDLE, MOVING_AT as PS2_MOVING_AT, MOVING_Y as PS2_MOVING_Y, RADIUS as PS2_RADIUS, SIN as PS2_SIN, SQUARE as PS2_SQUARE, SQUARE_SIZE as PS2_SQUARE_SIZE, SQUARE_Y as PS2_SQUARE_Y, STEP as PS2_STEP, STILL as PS2_STILL, TURNING as PS2_TURNING, UPLOAD as PS2_UPLOAD, VU1_TAG as PS2_VU1_TAG, madeUpPs2In3d, madeUpPs2OnVu1, madeUpPs2Textured } from '../made-up-ps2.mjs';
import { SCREENS as PS2_SCREENS, madeUpPs2Events, madeUpPs2Layout, madeUpPs2Screens } from '../made-up-ps2-gs.mjs';
import { madeUpPs2EeVu } from '../made-up-ps2-ee-vu.mjs';
import * as ps2Sound from '../made-up-ps2-iop.mjs';
import { madeUpPs2Reads } from '../made-up-ps2-reads.mjs';
import { madeUpPs2Cards } from '../made-up-ps2-cards.mjs';
import * as gcProgram from '../made-up-gamecube.mjs';

export const SEED = Number(process.env.SEED || 0x5EED);

// The same version 4 CHD as version 3 made it: a header of 120 bytes, with the hunk's size and the SHA-1 elsewhere in
// it, and every place after it 12 bytes further on
function asVersion3(v4) {
  const shift = 12, hunks = v4.readUInt32BE(24), header = Buffer.alloc(120), rest = Buffer.from(v4.subarray(108));
  v4.copy(header, 0, 0, 44);
  header.writeUInt32BE(120, 8);
  header.writeUInt32BE(3, 12);
  header.writeUInt32BE(v4.readUInt32BE(44), 76);
  v4.copy(header, 80, 48, 68);
  for (let n = 0; n < hunks; n++) {
    const kind = rest[n * 16 + 15] & 15;
    if (kind === 1 || kind === 2) rest.writeBigUInt64BE(rest.readBigUInt64BE(n * 16) + BigInt(shift), n * 16);
  }
  const metaAt = Number(v4.readBigUInt64BE(36));
  if (metaAt) header.writeBigUInt64BE(BigInt(metaAt + shift), 36);
  for (let at = metaAt; at;) {
    const next = rest.readUIntBE(at - 108 + 10, 6);
    if (next) rest.writeUIntBE(next + shift, at - 108 + 10, 6);
    at = next;
  }
  return Buffer.concat([header, rest]);
}

// A version 5 CHD with no codec: each hunk kept as it is, where its word in the map says in hunks, or nowhere for one
// of zeros
function unpackedChd(data, hunkBytes) {
  const hunks = Math.ceil(data.length / hunkBytes), header = Buffer.alloc(124), map = Buffer.alloc(hunks * 4), pieces = [];
  let at = Math.ceil((124 + map.length) / hunkBytes) * hunkBytes;
  pieces.push(Buffer.alloc(at - 124 - map.length));
  for (let n = 0; n < hunks; n++) {
    const hunk = Buffer.alloc(hunkBytes);
    data.copy(hunk, 0, n * hunkBytes, Math.min(data.length, (n + 1) * hunkBytes));
    if (hunk.every(byte => !byte)) continue;
    map.writeUInt32BE(at / hunkBytes, n * 4);
    pieces.push(hunk);
    at += hunkBytes;
  }
  header.write('MComprHD', 0, 'latin1');
  header.writeUInt32BE(124, 8);
  header.writeUInt32BE(5, 12);
  header.writeBigUInt64BE(BigInt(data.length), 32);
  header.writeBigUInt64BE(124n, 40);
  header.writeUInt32BE(hunkBytes, 56);
  header.writeUInt32BE(2048, 60);
  return Buffer.concat([header, map, ...pieces]);
}

// A CD of these tracks as a CHD keeps it, for writeChd: each frame the bytes that kind of track keeps of a sector, sound
// the other way round, each track padded to four frames, and what each track is, said in the order of the last first
function cdOf(tracks) {
  const frames = [], metadata = [];
  tracks.forEach(({ type, size, bytes, pregap = 0, stored = false, postgap = 0 }, i) => {
    const count = bytes.length / size;
    for (let s = 0; s < count; s++) {
      const frame = Buffer.alloc(2448);
      bytes.copy(frame, 0, s * size, (s + 1) * size);
      if (type === 'AUDIO') frame.subarray(0, 2352).swap16();
      frames.push(frame);
    }
    for (let pad = count; pad % 4; pad++) frames.push(Buffer.alloc(2448));
    metadata.unshift(['CHT2', `TRACK:${i + 1} TYPE:${type} SUBTYPE:NONE FRAMES:${count} PREGAP:${pregap} PGTYPE:${stored ? 'VAUDIO' : 'MODE1'} PGSUB:RW POSTGAP:${postgap}`]);
  });
  return [Buffer.concat(frames), { metadata }];
}

// A disc as the page reads it: kit/copy/disc.js with only its own decoders, as a browser has no others, where the
// tools' reader undoes deflate with Node's zlib and zstd too. A .cue's files are the ones beside it.
async function pageDisc(path) {
  const sources = [await fileSource(path)];
  const close = () => Promise.all(sources.map(each => each.close()));
  const disc = await openPageDisc(sources[0], {
    open: async name => {
      const beside = resolve(dirname(path), name);
      if (relative(dirname(path), beside).startsWith('..') || !existsSync(beside)) return null;
      sources.push(await fileSource(beside));
      return sources.at(-1);
    },
  }).catch(async error => {
    await close();
    throw error;
  });
  if (!disc) {
    await close();
    return null;
  }
  return Object.assign(disc, { close });
}

// the same made-up scenes every run, from a seed
export function random(seed) {
  let s = seed >>> 0;
  const next = () => {
    s = (s + 0x6D2B79F5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
  const int = n => Math.floor(next() * n);
  return { next, int, chance: p => next() < p, pick: list => list[int(list.length)] };
}

// how many pictures of their own the frames a program for a computer wrote have, each its width, its height and its
// pixels (kit/c/native.c)
function pictures(frames) {
  const seen = new Set();
  for (let at = 0, size; at < frames.length; at += size) {
    size = 8 + frames.readUInt32LE(at) * frames.readUInt32LE(at + 4) * 4;
    seen.add(createHash('sha1').update(frames.subarray(at, at + size)).digest('hex'));
  }
  return seen.size;
}

// each frame's buttons, as the page gives them, from a recording's list of what's held from which frame on
function heldOf({ held }, machine, frames) {
  const from = new Map(held.map(([frame, names]) => [frame, names.reduce((buttons, name) => buttons | 1 << machine.buttons.indexOf(name), 0)]));
  let now = 0;
  return Array.from({ length: frames }, (_, n) => (now = from.get(n) ?? now));
}

/** Runs every check here. `work` is a folder to build in, `check(ok, what)` takes each result, and `exe(name)` gives
 *  where a program of that name is built. */
export async function bothWaysChecks({ work, check, exe }) {
  // a game built for this computer and as WebAssembly, run in Node as the page runs it, a frame at a time with the same
  // buttons and start point: every frame's picture and every sound sample the same. Gives each frame's first word
  // With `disc`, a file's path, the game is given that disc in place of a copy: the program for the computer reads it
  // itself (kit/c/host-disc.c), and the WebAssembly is given its sectors as the page gives them (kit/c/game.js discOf),
  // from the page's own reader (kit/copy/disc.js)
  // With `module`, the program for the computer is built from the same module turned into C by wasm2c (lib/c.mjs,
  // buildNative's `module`), the game's own C left out, and `pausedBy` names the module's function that says a frame is
  // paused partway through. With `touches`, each frame's touch of the console's touched screen, { x, y } or null, is
  // given both ways too, as the page gives it before each frame
  let testLoaderExe = null;
  const ensureLoader = () => {
    if (testLoaderExe) return testLoaderExe;
    const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const out = exe('test-loader');
    const libs = process.platform === 'linux' ? ['-ldl'] : [];
    execFileSync(compiler, [
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter',
      '-I', LAUNCHER_DIR, '-o', out,
      join(LAUNCHER_DIR, 'test_loader.c'), join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'), join(LAUNCHER_DIR, 'ed25519.c'), ...libs,
    ], { encoding: 'utf8' });
    testLoaderExe = out;
    return out;
  };

  async function bothWays({ what, name, source, kit, machine, cartridge, words, held, forComputer = source, differs = false, disc = null, anySize = false, module = false, pausedBy, touches = null, lists = false, cards = false, sharedModule = false, launcherBin = null, meta = null }) {
    const step = machine.sound * (machine.frame[0] / machine.frame[1]);
    if (!disc) writeFileSync(join(work, `${name}.copy`), cartridge);
    writeFileSync(join(work, `${name}-buttons`), `${held.map((buttons, n) => (touches?.[n] ? `${buttons} ${touches[n].x} ${touches[n].y}` : buttons)).join('\n')}\n`);
    const wasmFile = await buildWasm([source, ...kit.sources], join(work, `${name}.wasm`), kit);
    // from the module of the C the computer's program is to be, which is another C only to find a difference
    const computerModule = forComputer === source ? wasmFile : module ? await buildWasm([forComputer, ...kit.sources], join(work, `${name}-computer.wasm`), kit) : null;
    const outFile = join(work, `${name}.out`), soundFile = join(work, `${name}.sound`), listsFile = join(work, `${name}.lists`), savFile = `${outFile}.sav`;
    rmSync(savFile, { force: true });
    let said;
    if (sharedModule) {
      const lib = join(work, `${name}${sharedLibExt()}`);
      await buildModule(
        module ? kit.launcherHost.module : [...kit.launcherHost.direct, forComputer],
        lib,
        { ...kit, ...(module ? { module: computerModule, ...(pausedBy ? { paused: pausedBy } : {}) } : {}), meta },
      );
      if (launcherBin) {
        said = execFileSync(launcherBin, [
          lib, disc ?? join(work, `${name}.copy`),
          '--allow-unsigned',
          '--headless', '--frames', String(held.length),
          '--buttons', join(work, `${name}-buttons`),
          '--dump', outFile, '--dump-sound', soundFile,
          '--start-point', words,
        ], { encoding: 'utf8', env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' } });
      } else {
        const loader = ensureLoader();
        said = execFileSync(loader, ['--allow-unsigned', '--run', lib, disc ?? join(work, `${name}.copy`), join(work, `${name}-buttons`), outFile, words, soundFile], { encoding: 'utf8' });
      }
    } else {
      const program = module ? await buildNative(kit.forModule, exe(name), { ...kit, module: computerModule, ...(pausedBy ? { paused: pausedBy } : {}) }) : buildNative([forComputer, ...kit.native], exe(name), kit);
      said = execFileSync(program, [disc ?? join(work, `${name}.copy`), join(work, `${name}-buttons`), outFile, words, soundFile, ...(lists ? [listsFile] : [])], { encoding: 'utf8' });
    }
    const went = Number(/^(\d+) frames went on after a pause/m.exec(said)?.[1] ?? NaN);
    const frames = readFileSync(outFile), heard = readFileSync(soundFile), listBytes = lists ? readFileSync(listsFile) : null;
    rmSync(outFile, { force: true });
    rmSync(soundFile, { force: true });
    if (lists) rmSync(listsFile, { force: true });
    const compiled = new WebAssembly.Module(readFileSync(wasmFile));
    const nothing = () => {};
    const { exports: wasm } = new WebAssembly.Instance(compiled, { dreamports: { save_read: nothing, save_write: nothing, unlock: nothing } });
    const theirDisc = disc && await pageDisc(disc);
    // every run of sectors the game has asked for, read and handed over, until it asks for no more
    let served = 0;
    const serve = async () => {
      for (let count; theirDisc && (count = wasm.dp_disc_wanted());) {
        const bytes = await theirDisc.read(wasm.dp_disc_wanted_lba(), count);
        new Uint8Array(wasm.memory.buffer, wasm.dp_disc_buffer(), bytes.length).set(bytes);
        wasm.dp_disc_have();
        served += count;
      }
    };
    if (theirDisc) {
      wasm.dp_disc(theirDisc.kind === 'cd' ? 1 : 2, theirDisc.sectors, theirDisc.layerBreak);
      for (const t of theirDisc.tracks) wasm.dp_disc_track(t.number, { audio: 0, mode1: 1, mode2: 2 }[t.type], t.first, t.pregap, t.sectors);
    } else {
      const at = wasm.dp_rom(cartridge.length);
      new Uint8Array(wasm.memory.buffer, at, cartridge.length).set(cartridge);
    }
    const text = new TextEncoder().encode(words);
    const wordsAt = wasm.dp_start_point(text.length);
    new Uint8Array(wasm.memory.buffer, wordsAt, text.length).set(text);
    wasm.dp_start();
    await serve();
    let frameAt = 0, soundAt = 0, wrongFrame = -1, wrongSound = -1, wrongDrawList = -1, wrongSoundList = -1, loudest = 0;
    const sizes = new Set(), firsts = [], drawLists = new Set(), soundLists = new Set();
    const max = wasm.dp_sound_render_max();
    let again = 0;
    const paused = () => !!(wasm.waits_paused ?? wasm.dp_paused)?.();
    for (const [n, buttons] of held.entries()) {
      // a game left paused as it started, for its disc's first sectors, goes on in its first frame
      if (paused()) again++;
      const touch = touches?.[n];
      wasm.dp_touch?.(touch ? touch.x : 0, touch ? touch.y : 0, touch ? 1 : 0);
      wasm.dp_step(buttons);
      // a game paused partway through its frame is called again, as the page calls it once it has what the game waits
      // for: at once for a game that waits for nothing, and once its sectors are there for one that reads a disc
      for (;;) {
        await serve();
        if (!paused()) break;
        again++;
        wasm.dp_step(buttons);
      }
      if (lists) {
        const at = n * 16;
        const dl = listBytes.readUInt32LE(at), dlc = listBytes.readUInt32LE(at + 4);
        const sl = listBytes.readUInt32LE(at + 8), slc = listBytes.readUInt32LE(at + 12);
        drawLists.add(dl);
        soundLists.add(sl);
        if ((dl !== (wasm.dp_draw_list() >>> 0) || dlc !== (wasm.dp_draw_list_count() >>> 0)) && wrongDrawList < 0) wrongDrawList = n;
        if ((sl !== (wasm.dp_sound_list() >>> 0) || slc !== (wasm.dp_sound_list_count() >>> 0)) && wrongSoundList < 0) wrongSoundList = n;
      }
      const count = Math.floor((n + 1) * step) - Math.floor(n * step), first = wasm.dp_sound_render(count) >> 2, samples = new Float32Array(wasm.memory.buffer);
      for (let i = 0; i < count; i++) {
        for (const side of [0, 1]) {
          const sample = heard.readInt16LE(soundAt);
          loudest = Math.max(loudest, Math.abs(sample));
          if (sample !== Math.round(samples[first + side * max + i] * 512) && wrongSound < 0) wrongSound = n;
          soundAt += 2;
        }
      }
      const pixels = wasm.dp_draw(), width = wasm.dp_width(), height = wasm.dp_height();
      sizes.add(`${width} by ${height}`);
      const theirs = new Uint32Array(wasm.memory.buffer, pixels, width * height);
      if (frames.readUInt32LE(frameAt) !== width || frames.readUInt32LE(frameAt + 4) !== height) wrongFrame = wrongFrame < 0 ? n : wrongFrame;
      for (let i = 0; i < width * height && wrongFrame < 0; i++) if (frames.readUInt32LE(frameAt + 8 + i * 4) !== theirs[i]) wrongFrame = n;
      firsts.push(frames.readUInt32LE(frameAt + 8));
      frameAt += 8 + width * height * 4;
    }
    const cardBytes = cards ? new Uint8Array(wasm.memory.buffer, wasm.dp_memory_cards(), wasm.dp_memory_cards_size() >>> 0) : null;
    const savedBytes = cards && existsSync(savFile) ? readFileSync(savFile) : Buffer.alloc(0);
    rmSync(savFile, { force: true });
    await theirDisc?.close();
    // built for the computer from C written wrong on purpose, the difference has to be found
    if (differs === 'draw') {
      check(wrongFrame >= 0 && wrongDrawList >= 0, `${what}: is found, the picture from frame ${wrongFrame} and the draw list from frame ${wrongDrawList}`);
      return { frames, firsts, loudest, again, went, wrongFrame, wrongSound, wrongDrawList, wrongSoundList, drawLists, soundLists };
    }
    if (differs) {
      check(wrongFrame >= 0 && wrongSound >= 0 && (!lists || wrongSoundList >= 0), `${what}: is found, the picture from frame ${wrongFrame} and the sound from frame ${wrongSound}${lists ? `, sound list from frame ${wrongSoundList}` : ''}`);
      return { frames, firsts, loudest, again, went, wrongFrame, wrongSound, wrongDrawList, wrongSoundList, drawLists, soundLists };
    }
    check(wrongFrame < 0 && frameAt === frames.length, `${what}: its ${held.length} frames are the same built for this computer and as WebAssembly${wrongFrame < 0 ? '' : `, but not frame ${wrongFrame}`}`);
    check(wrongSound < 0 && soundAt === heard.length, `${what}: and so is every sound sample, ${soundAt / 4} of them${wrongSound < 0 ? '' : `, but not at frame ${wrongSound}`}`);
    if (lists) {
      check(wrongDrawList < 0 && listBytes.length === held.length * 16, `${what}: and so is every frame's draw list${wrongDrawList < 0 ? '' : `, but not at frame ${wrongDrawList}`}`);
      check(wrongSoundList < 0, `${what}: and so is every frame's sound list${wrongSoundList < 0 ? '' : `, but not at frame ${wrongSoundList}`}`);
    }
    if (cards) check(cardBytes.length > 0 && savedBytes.equals(cardBytes), `${what}: and the memory cards hold the same ${savedBytes.length} bytes`);
    if (!anySize) check(sizes.size === 1 && sizes.has(machine.screen.join(' by ')), `${what}: at the console's screen, ${[...sizes].join(', ')}`);
    return { frames, firsts, loudest, again, went, served, drawLists, soundLists };
  }

  // a game on a console with no kit in C of its own, on the base alone: the made-up console's test game (made-up-game.c)
  // and the starting point there
  console.log('\nA game in C on a console with no kit of its own');
  {
    const MADE_UP = cKit('made-up'), machine = CONSOLES['made-up'];
    const game = fileURLToPath(new URL('../made-up-game.c', import.meta.url)), start = join(work, 'start-made-up.c');
    writeFileSync(start, startingFiles('made-up', { console: 'made-up', name: 'Made Up (World)', title: 'MADEUP', code: 'MU', sha1: '' }, { language: 'c' })['src/main.c']);
    const cartridge = Buffer.concat([Buffer.from('MADEUP'), Buffer.from(new Uint16Array([0x001F, 0x07E0, 0xF800, 0xFFFF, 0x0000, 0, 0, 0]).buffer)]);
    const r = random(SEED + 3), words = 'proof&later=37';
    const held = Array.from({ length: 200 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    for (const [what, source] of [['the made-up console\'s test game', game], ['the starting point', start]]) {
      const name = what === 'the starting point' ? 'start-made-up' : 'made-up';
      const { frames } = await bothWays({ what, name, source, kit: MADE_UP, machine, cartridge, words, held });
      if (source === game) {
        // the bar starts where the start point's word says, 37 pixels across, and moves a pixel a frame
        const bar = frames.readUInt32LE(8 + 37 * 4), next = frames.readUInt32LE(8 + machine.screen[0] * machine.screen[1] * 4 + 8 + 38 * 4);
        check(bar === next && bar === (0xFF000000 >>> 0), `${what}: reads the start point's word, as its bar starts at 37`);
      } else {
        const BLUE_WORD = 0xFFFF0000, GREEN_WORD = 0xFF00FF00;
        const wrong = held.findIndex((buttons, n) => frames.readUInt32LE(n * (8 + machine.screen[0] * machine.screen[1] * 4) + 8) !== (buttons ? GREEN_WORD : BLUE_WORD));
        check(wrong < 0, `${what}: blue, and green while a button is held${wrong < 0 ? '' : `, but not frame ${wrong}`}`);
      }
    }
  }

  // The same games built for the computer from their own module, turned into C by wasm2c (lib/c.mjs, buildNative's
  // `module`), as a game of twins is and every game on a console whose values are at the console's addresses: the
  // made-up console's test game, the sums of products to their last bits, and the game that waits, pauses partway and
  // runs a second program beside itself, which the module does by the Asyncify pass's own code, with no coroutine on
  // top. Every frame and sample has to be the same as the module's as WebAssembly, and a wait a frame short found
  console.log('\nGames built for the computer from their own module, turned into C by wasm2c');
  {
    const MADE_UP = cKit('made-up'), machine = CONSOLES['made-up'], A = 1 << machine.buttons.indexOf('A'), r = random(SEED + 11);
    let now = 0;
    const held = Array.from({ length: 600 }, (_, n) => (n % 23 === 0 ? (now = r.chance(0.5) ? A : 1 << r.int(machine.buttons.length)) : now));
    const cartridge = Buffer.concat([Buffer.from('MADEUP'), Buffer.from(new Uint16Array([0x001F, 0x07E0, 0xF800, 0xFFFF, 0x0000, 0, 0, 0]).buffer)]);
    const here = name => fileURLToPath(new URL(name, import.meta.url));
    await bothWays({ what: 'the made-up console\'s test game, from its module', name: 'module-made-up', source: here('../made-up-game.c'), kit: MADE_UP, machine, cartridge, words: 'proof&later=37', held, module: true });
    await bothWays({ what: 'sums of products to their last bits, from their module', name: 'module-floats', source: here('./floats.c'), kit: MADE_UP, machine, cartridge: Buffer.from('FLOATS'), words: '', held, module: true });
    const waits = await bothWays({ what: 'the game that waits, from its module', name: 'module-waits', source: here('./waits.c'), kit: MADE_UP, machine, cartridge: Buffer.from('WAITS'), words: '', held, module: true, pausedBy: 'waits_paused' });
    check(waits.again > 0 && waits.went === waits.again, `the game that waits, from its module: paused partway through a frame ${waits.again} times as WebAssembly and ${waits.went} times on the computer, each answered by the host and gone on from by the module's own Asyncify`);
    const text = readFileSync(here('./waits.c'), 'utf8'), from = '    wait(3);\n  }\n}', short = join(work, 'module-waits-short.c');
    check(text.includes(from), 'the game has the wait the test shortens');
    writeFileSync(short, text.replace(from, '    wait(2);\n  }\n}'));
    await bothWays({ what: 'a wait a frame short in the module on the computer', name: 'module-waits-short', source: here('./waits.c'), forComputer: short, kit: MADE_UP, machine, cartridge: Buffer.from('WAITS'), words: '', held, differs: true, module: true, pausedBy: 'waits_paused' });
  }

  // a game that waits from inside its functions (c-kit/waits.c): as WebAssembly the Asyncify pass makes its waits work,
  // and on a computer the game runs on a stack of its own (kit/c/pause.c), and both have to give the same frames
  console.log('\nA game that waits from inside its functions, on a computer and as WebAssembly');
  {
    const MADE_UP = cKit('made-up'), machine = CONSOLES['made-up'];
    const source = fileURLToPath(new URL('./waits.c', import.meta.url)), text = readFileSync(source, 'utf8');
    const A = 1 << machine.buttons.indexOf('A');
    const r = random(SEED + 4);
    // buttons held a while at a time, so the game finds A held where it pauses, and not held
    let now = 0;
    const held = Array.from({ length: 600 }, (_, n) => (n % 23 === 0 ? (now = r.chance(0.5) ? A : 1 << r.int(machine.buttons.length)) : now));
    for (const [uses, pattern] of [['waits inside a loop', /while \(n--\) kit_wait_frame\(\);/], ['waits five calls deep', /descend\(5, frames\)/], ['pauses partway through a frame, twice', /kit_pause\(\);[^}]*kit_pause\(\);/],
      ['runs a second program beside itself from inside its own code', /if \(kit_run_beside\(second\)\)/], ['runs it from outside its own code too', /frames % 7 == 0\) kit_run_beside\(second\)/], ['has that program come back and start again', /turns \^= 0x10000;/]]) check(pattern.test(text), `it ${uses}`);
    const same = await bothWays({ what: 'the game that waits', name: 'waits', source, kit: MADE_UP, machine, cartridge: Buffer.from('WAITS'), words: '', held });
    check(same.again > 0 && same.again % 2 === 0, `the game that waits: paused partway through a frame ${same.again} times as WebAssembly, and went on in the same frame each time`);
    check(same.went === same.again, `the game that waits: and ${same.went} times on the computer, where the host calls the frame again (kit/c/host.c)`);
    check(new Set(same.firsts).size > 20, `the game that waits: its picture changes as it plays, ${new Set(same.firsts).size} first words over ${held.length} frames`);
    // the same game with one wait a frame short, on the computer only: the test has to be able to fail
    const short = join(work, 'waits-short.c'), from = '    wait(3);\n  }\n}';
    check(text.includes(from), 'the game has the wait the test shortens');
    writeFileSync(short, text.replace(from, '    wait(2);\n  }\n}'));
    await bothWays({ what: 'a wait a frame short on the computer', name: 'waits-short', source, forComputer: short, kit: MADE_UP, machine, cartridge: Buffer.from('WAITS'), words: '', held, differs: true });
    // sums of products come out the same to the last bit: the build for a computer never joins a multiply and an add
    // into one step, as a processor that can would round once where WebAssembly rounds twice (buildNative)
    await bothWays({ what: 'a game of sums of products, shown and played to their last bits', name: 'floats', source: fileURLToPath(new URL('./floats.c', import.meta.url)), kit: MADE_UP, machine, cartridge: Buffer.from('FLOATS'), words: '', held });
    // The host in place of the page (kit/c/host.c). A game that keeps a save (keeps.c), run three times with the same
    // save file: each run reads what the one before kept, the file is the save memory's bytes and nothing else, and no
    // second file is left beside it, even when a run that was stopped partway had left one
    const keeps = buildNative([fileURLToPath(new URL('./keeps.c', import.meta.url)), ...MADE_UP.native], exe('keeps'), MADE_UP);
    const out = join(work, 'keeps.out'), sav = `${out}.sav`, left = `${sav}.tmp`;
    const run = (buttons, to = out, copy = join(work, 'waits.copy')) => {
      writeFileSync(join(work, 'keeps-buttons'), `${buttons.join('\n')}\n`);
      return spawnSync(keeps, [copy, join(work, 'keeps-buttons'), to], { encoding: 'utf8' });
    };
    // the counts the last frame shows, in its first word
    const shown = () => { const frames = readFileSync(out); return frames.readUInt32LE(frames.length - machine.screen[0] * machine.screen[1] * 4) & 0xFFFF; };
    const kept = said => Number(/the save was kept (\d+) times/.exec(said.stdout)?.[1] ?? NaN);
    let said = run([0, A, A, 0, A]);
    let bytes = existsSync(sav) ? readFileSync(sav) : Buffer.alloc(0);
    check(said.status === 0 && bytes.length === 32 && bytes[0] === 1 && bytes[1] === 2 && bytes.subarray(2).every(byte => byte === 0xFF), `a game that keeps a save: its file is the save memory, 32 bytes, with 0xFF where nothing was written: ${bytes.subarray(0, 4).toString('hex')}…`);
    check(kept(said) === 3 && !existsSync(left), `a game that keeps a save: kept ${kept(said)} times, at its start and at each press, each time as a second file that took the first one's place, with none left beside it`);
    said = run([0, A]);
    bytes = readFileSync(sav);
    check(said.status === 0 && shown() === (2 | 3 << 8) && bytes[0] === 2 && bytes[1] === 3, `a game that keeps a save: the next run of the program reads it, its second start and third press: ${bytes.subarray(0, 2).toString('hex')}`);
    writeFileSync(left, 'half of a save, from a run stopped partway');
    said = run([0]);
    bytes = readFileSync(sav);
    check(said.status === 0 && bytes.length === 32 && bytes[0] === 3 && bytes[1] === 3 && !existsSync(left), 'a game that keeps a save: a second file left by a run stopped partway is never read as the save, and is gone after the next one');
    // a save that can't be kept is said, and the program doesn't end as if nothing happened: here its file's name is a folder's
    mkdirSync(`${join(work, 'kept-nowhere.out')}.sav`, { recursive: true });
    said = run([0], join(work, 'kept-nowhere.out'));
    check(said.status === 1 && /the save/.test(said.stderr) && !existsSync(`${join(work, 'kept-nowhere.out')}.sav.tmp`), `a game whose save can't be kept: the program says so and leaves no second file: ${said.stderr.trim().split('\n')[0]}`);
    // and a copy that isn't there is said, with its path
    said = run([0], out, join(work, 'no-such-copy'));
    check(said.status === 1 && said.stderr.includes('no-such-copy'), `a copy that isn't there: the program says so: ${said.stderr.trim()}`);

    // a second program on the same host, which answers a game's pauses itself, and says no to one (host-check.c)
    const hostCheck = buildNative([source, fileURLToPath(new URL('./host-check.c', import.meta.url)), ...MADE_UP.native.filter(file => !file.endsWith('native.c'))], exe('host-check'), MADE_UP);
    const told = spawnSync(hostCheck, [join(work, 'waits.copy'), join(work, 'no-such-copy')], { encoding: 'utf8' });
    const line = start => told.stdout.split('\n').find(each => each.startsWith(start))?.slice(start.length).trim();
    check(told.status === 0 && line('missing copy read:') === '0' && line('missing copy said:') === 'yes' && line('copy read:') === '1, 5 bytes, problem after: no', `a program on the host: a copy that isn't there gives the game nothing and is said, and the copy that is there is read whole: ${line('copy read:')}`);
    check(line('refused:') === 'yes, still paused after: 1' && line('frames that went on before the refusal:') === '2' && line('asked:') === '5', `a program on the host: it answers each pause itself, and one it says no to leaves the game paused there: ${line('refused:')}, asked ${line('asked:')} times`);
    check(line('the same frame went on after:') === '2, paused after: 0', `a program on the host: the same frame then goes on from where it paused, through both of its pauses: ${line('the same frame went on after:')}`);
    check(line('with no answer, frames went on:') === 'yes' && line('picture:') === 'yes', 'a program on the host: with nothing to fetch, a paused frame is just called again');

    // a game that goes deeper than its stack stops at the page below it, in its second frame
    const deep = buildNative([fileURLToPath(new URL('./deep.c', import.meta.url)), ...MADE_UP.native], exe('deep'), MADE_UP);
    writeFileSync(join(work, 'deep-buttons'), '0\n0\n0\n');
    const stopped = spawnSync(deep, [join(work, 'waits.copy'), join(work, 'deep-buttons'), join(work, 'deep.out')], { encoding: 'utf8' });
    // the system's word for it: SIGSEGV on Linux, SIGBUS on a Mac
    check(process.platform === 'win32' ? stopped.status !== 0 : ['SIGSEGV', 'SIGBUS'].includes(stopped.signal), `a game that goes deeper than its stack is stopped by the system there: ${stopped.signal ?? `status ${stopped.status}`}`);
  }

  // the Game Boy Advance kit in C (kit/gba/c/), played by its own program for a computer (kit/gba/c/native.c) and as
  // WebAssembly as that program plays it (gba.mjs): a new game's starting point; the games that read the start point's
  // words and keep a save (c-kit.mjs); the game that is its own sound engine (test:sound-console); made-up songs on the
  // kit's sound engine with a game's calls between frames, as a plain game makes them and timed as Sonic Advance's
  // (songs.mjs); and a game that waits from inside its functions as it draws with every part of the video hardware it
  // uses. Every frame's picture and every sound sample has to be the same, and a colour and a call written another way
  // on the computer only have to be found.
  console.log('\nThe Game Boy Advance kit in C');
  {
    const GBA = cKit('gba'), here = path => fileURLToPath(new URL(path, import.meta.url));
    const sampled = keys => keys.reduce((sum, _, f) => sum + samplesOf(f), 0);
    async function gbaBothWays({ what, name, source, forComputer = source, cartridge, words = '', keys, differs = false }) {
      const copy = join(work, `${name}.gba`);
      writeFileSync(copy, cartridge);
      const wasm = await buildWasm([source, ...GBA.sources], join(work, `${name}.wasm`), GBA);
      const program = buildNative([forComputer, ...GBA.native], exe(name), GBA);
      const ours = playProgram(program, copy, keys, { work, name, words }), theirs = playPage(wasm, cartridge, keys, { words });
      const first = firstDifferences(ours, theirs);
      if (!differs) {
        check(ours.status === 0 && ours.frames === keys.length && first.picture === null, `${what}: its ${keys.length} frames are the same built for this computer and as WebAssembly${first.picture === null ? '' : `, but not frame ${first.picture}`}${ours.status ? `: ${ours.said}` : ''}`);
        check(first.sound === null, `${what}: and so is every sound sample, ${sampled(keys)} of them${first.sound === null ? '' : `, but not at frame ${first.sound}`}`);
      }
      return { first, pictures: new Set(theirs.hashes.picture).size, loudest: theirs.loudest };
    }
    const r = random(SEED + 9);
    const keys = Array.from({ length: 240 }, () => (r.chance(0.5) ? 0 : 1 << r.int(10)));
    const { rom } = madeUpGame({ size: 1 << 20 });
    const start = join(work, 'start-gba.c');
    writeFileSync(start, startingFiles('test-gba', { console: 'gba', name: 'Test (World)', title: 'TEST', code: 'TEST', sha1: '' }, { language: 'c' })['src/main.c']);
    const started = await gbaBothWays({ what: 'the Game Boy Advance starting point', name: 'start-gba', source: start, cartridge: rom, words: 'proof', keys });
    check(started.pictures === 2, `the Game Boy Advance starting point: blue, and green while a button is held, ${started.pictures} pictures`);
    // a green a step off on the computer only, found where a button is first held
    const off = join(work, 'start-gba-off.c');
    writeFileSync(off, readFileSync(start, 'utf8').replace('0x03E0', '0x03E1'));
    const offAt = (await gbaBothWays({ what: 'a colour written another way', name: 'start-gba-off', source: start, forComputer: off, cartridge: rom, words: 'proof', keys, differs: true })).first;
    check(offAt.picture === keys.findIndex(held => held) && offAt.sound === null, `a colour a step off on the computer only: found at frame ${offAt.picture}, where a button is first held, and not in the sound`);
    const WORDS = 'proof&unlocked=1&level=-3&name=a%20b+c%C3%A9&x=0x1F&d=5&d=6&f=2.9&bad=abc&empty=&pct=%zz%4';
    await gbaBothWays({ what: 'a game that reads the start point\'s words', name: 'start-words-gba', source: here('./start.c'), cartridge: rom, words: WORDS, keys: keys.slice(0, 60) });
    await gbaBothWays({ what: 'a game that keeps a save', name: 'saves-gba', source: here('./saves.c'), cartridge: rom, keys: keys.slice(0, 60) });
    const sounding = await gbaBothWays({ what: 'a game that is its own sound engine', name: 'sound-console-gba', source: here('../sound-console/game.c'), cartridge: rom, keys: keys.slice(0, 60) });
    check(sounding.loudest > 20, `a game that is its own sound engine: heard, as loud as ${sounding.loudest} of the proof tools' steps`);
    // made-up songs, started and changed by a game's calls between its frames, on the kit's engine (sound.c, m4a.c)
    const { rom: songs, layout } = madeUpSongs(random(SEED + 99));
    const songKeys = Array.from({ length: 600 }, () => 0);
    for (const [kind, callOf, timing] of [['as a plain game makes them', randomCall, null], ['timed as Sonic Advance\'s', randomTimedCall, SONIC_ADVANCE_TIMING]]) {
      const calls = random(SEED + 400 + (timing ? 1 : 0));
      const made = Array.from({ length: songKeys.length }, (_, f) => (f === 0 ? [['songStart', 0]] : calls.chance(0.04) ? [callOf(calls, layout)] : []));
      const game = join(work, `songs-gba-${timing ? 'timed' : 'plain'}.c`);
      writeFileSync(game, songsGame(layout, songKeys.length, f => made[f], timing));
      const played = await gbaBothWays({ what: `made-up songs with a game's calls ${kind}`, name: `songs-gba-${timing ? 'timed' : 'plain'}`, source: game, cartridge: Buffer.from(songs), keys: songKeys });
      check(played.loudest > 20, `made-up songs with a game's calls ${kind}: heard, as loud as ${played.loudest} of the proof tools' steps`);
      if (timing) continue;
      // every song stopped at frame 300 on the computer only, found in the sound of the next frame the engine mixes, and
      // not in the picture
      const stopped = join(work, 'songs-gba-stopped.c');
      writeFileSync(stopped, songsGame(layout, songKeys.length, f => (f === 300 ? [...made[f], ['allStop']] : made[f])));
      const stopAt = (await gbaBothWays({ what: 'a call made another way', name: 'songs-gba-stopped', source: game, forComputer: stopped, cartridge: Buffer.from(songs), keys: songKeys, differs: true })).first;
      check(stopAt.sound === 301 && stopAt.picture === null, `the songs stopped at frame 300 on the computer only: found in the sound at frame ${stopAt.sound}, the first the engine mixes after the call, and not in the picture`);
    }
    // waits from inside its functions as it draws, with A held a while at a time
    let now = 0;
    const waitKeys = Array.from({ length: 600 }, (_, n) => (n % 29 === 0 ? (now = r.chance(0.5) ? 1 : 1 << r.int(10)) : now));
    const waited = await gbaBothWays({ what: 'a Game Boy Advance game that waits from inside its functions', name: 'waits-gba', source: here('./gba-waits.c'), cartridge: rom, keys: waitKeys });
    check(waited.pictures > 100, `a Game Boy Advance game that waits from inside its functions: its picture changes as it plays, ${waited.pictures} pictures over ${waitKeys.length} frames`);
  }

  // the NES kit in C (kit/nes/c/): the made-up NES program's Dreamport (made-up-nes.c), which test:real-console proves on
  // the real emulator, and the starting point there, each the same both ways, from power-on and from a start point
  console.log('\nThe NES kit in C');
  {
    const NES = cKit('nes'), machine = CONSOLES.nes;
    const { rom } = madeUpNes();
    const numbers = { SCROLL: RAM.scroll, X: RAM.x, Y: RAM.y, BACKDROP: RAM.backdrop, START_X: NES_START.x, START_Y: NES_START.y, START_BACKDROP: NES_START.backdrop, PRESSED_BACKDROP: NES_START.pressedBackdrop, SPRITE: NES_START.sprite, TIMER, PALETTE_AT, MOVED: 1 };
    const program = join(work, 'made-up-nes.c'), start = join(work, 'start-nes.c');
    writeFileSync(program, readFileSync(fileURLToPath(new URL('../made-up-nes.c', import.meta.url)), 'utf8').replace(/@([A-Z_]+)@/g, (_, key) => numbers[key]));
    writeFileSync(start, startingFiles('test-nes', { console: 'nes', name: 'Test NES (World)', title: 'TEST', code: '', sha1: '' }, { language: 'c' })['src/main.c']);
    const r = random(SEED + 4);
    const held = Array.from({ length: 240 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    // a colour as the proof tools see the emulator show it, five bits each, red lowest, as the kit's words
    const eight = five => five << 3 | five >> 2;
    const word = c => (0xFF000000 | eight(c >> 10 & 31) << 16 | eight(c >> 5 & 31) << 8 | eight(c & 31)) >>> 0;
    const GREY = word(0x39CE), BLUE = word(0x74E4), GREEN = word(0x02A0);
    for (const words of ['proof', 'proof&scroll=50']) {
      const { firsts, loudest } = await bothWays({ what: `the made-up NES program${words === 'proof' ? '' : ' from a start point'}`, name: 'made-up-nes', source: program, kit: NES, machine, cartridge: rom, words, held });
      if (words === 'proof') {
        check(firsts[0] === GREY && firsts[3] !== GREY, 'the made-up NES program: grey while the PPU warms up, then its picture');
        check(loudest > 20, `the made-up NES program: its pulse and triangle sound, as loud as ${loudest} of the console's steps`);
      } else check(firsts[0] !== GREY, 'the made-up NES program from a start point: playing at once, with no warm-up');
    }
    const { firsts } = await bothWays({ what: 'the NES starting point', name: 'start-nes', source: start, kit: NES, machine, cartridge: rom, words: 'proof', held });
    const wrong = held.findIndex((buttons, n) => firsts[n] !== (n === 0 ? GREY : buttons ? GREEN : BLUE));
    check(wrong < 0, `the NES starting point: grey as the PPU warms up, then blue, and green while a button is held${wrong < 0 ? '' : `, but not frame ${wrong}`}`);
    // the made-up program built for the computer from its own module, as a game of twins on the NES is (lib/c.mjs)
    await bothWays({ what: 'the made-up NES program, from its module', name: 'made-up-nes-module', source: program, kit: NES, machine, cartridge: rom, words: 'proof', held, module: true });
    // the same program with the sprite moved two pixels a step and the first pulse a step quieter with A held, on the
    // computer only: found in the picture and in the sound
    const text = readFileSync(program, 'utf8'), changes = [['static int moved = 1;', 'static int moved = 2;'], ['(buttons & BUTTON_A) ? 0xBF : 0xB0', '(buttons & BUTTON_A) ? 0xBE : 0xB0']];
    check(changes.every(([from]) => text.includes(from)), 'the made-up NES program has the lines the test writes another way');
    const other = join(work, 'made-up-nes-other.c');
    writeFileSync(other, changes.reduce((made, [from, to]) => made.replace(from, to), text));
    await bothWays({ what: 'the made-up NES program written another way on the computer', name: 'made-up-nes-other', source: program, forComputer: other, kit: NES, machine, cartridge: rom, words: 'proof', held, differs: true });

    // reset reuse and the second controller ($4017)
    const pad2Source = join(work, 'nes-pad2.c');
    writeFileSync(pad2Source, [
      '#include "nes.h"',
      'void game_start(void) { kit_start_number("scroll", 0); }',
      'void game_step(uint32_t buttons) {',
      '  (void)buttons;',
      '  nes_write(0x4016, 1);',
      '  nes_write(0x4016, 0);',
      '  uint8_t p1 = 0, p2 = 0;',
      '  for (int i = 0; i < 8; i++) {',
      '    p1 |= (nes_read(0x4016) & 1) << i;',
      '    p2 |= (nes_read(0x4017) & 1) << i;',
      '  }',
      '  uint8_t ninth = nes_read(0x4017);',
      '  nes_write(0x2006, 0x3F); nes_write(0x2006, 0x00);',
      '  nes_write(0x2007, p1 == 0x5A && p2 == 0xA5 && ninth == 0x41 ? 0x1A : 0x12);',
      '}',
    ].join('\n'));
    const pad2Module = new WebAssembly.Module(readFileSync(await buildWasm([pad2Source, ...NES.sources], join(work, 'nes-pad2.wasm'), NES)));
    const nothing = () => {};
    const { exports: pad2 } = new WebAssembly.Instance(pad2Module, { dreamports: { save_read: nothing, save_write: nothing, unlock: nothing } });
    const bigChrRom = Buffer.alloc(16 + 0x4000 + 8 * 0x2000);
    bigChrRom.write('NES\x1A', 0, 'binary');
    bigChrRom[4] = 1;
    bigChrRom[5] = 8;
    const loadOnce = words => {
      const romAt = pad2.dp_rom(bigChrRom.length);
      new Uint8Array(pad2.memory.buffer, romAt, bigChrRom.length).set(bigChrRom);
      const enc = new TextEncoder().encode(words);
      const wordsAt = pad2.dp_start_point(enc.length);
      new Uint8Array(pad2.memory.buffer, wordsAt, enc.length).set(enc);
      pad2.dp_start();
    };
    loadOnce('proof&scroll=12');
    const bytesAfterFirst = pad2.memory.buffer.byteLength;
    for (let i = 0; i < 20; i++) loadOnce(`proof&scroll=${i}`);
    check(pad2.memory.buffer.byteLength === bytesAfterFirst, 'repeated dp_rom, dp_start_point and NES CHR-ROM resets reuse their WebAssembly buffers');
    pad2.dp_step(0);
    pad2.dp_step(0xA55A);
    const pad2Color = new Uint32Array(pad2.memory.buffer, pad2.dp_draw(), 1)[0];
    check(pad2Color === GREEN, 'the NES second controller ($4017) shifts bits 8-15 and then 0x41');
    // and the same both ways, with both controllers' buttons from a seed and the pair the program looks for now and then,
    // on a cartridge with eight banks of CHR-ROM
    const pads = random(SEED + 8), A55A = 0xA55A;
    const padsHeld = Array.from({ length: 120 }, () => (pads.chance(0.3) ? A55A : pads.int(0x10000)));
    const padded = await bothWays({ what: 'the NES with both controllers', name: 'nes-pad2', source: pad2Source, kit: NES, machine, cartridge: bigChrRom, words: 'proof&scroll=12', held: padsHeld });
    check(padded.firsts.some(first => first === GREEN) && padded.firsts.some(first => first !== GREEN), 'the NES with both controllers: green where the second controller gives its pair, and not elsewhere');
  }

  // the Game Boy kit in C (kit/gbc/c/), for the Game Boy and the Game Boy Color: the made-up program's Dreamport
  // (made-up-gb.c), which test:real-gb proves on the real emulator, and the starting point there, each the same both ways
  console.log('\nThe Game Boy kit in C');
  for (const id of ['gb', 'gbc']) {
    const GB = cKit(id), machine = CONSOLES[id], colour = id === 'gbc';
    const { rom } = madeUpGb({ colour });
    const numbers = numbersFor({ colour, playsFrom: 8 });
    const program = join(work, `made-up-${id}.c`), start = join(work, `start-${id}.c`);
    writeFileSync(program, readFileSync(fileURLToPath(new URL('../made-up-gb.c', import.meta.url)), 'utf8').replace(/@([A-Z_]+)@/g, (_, key) => numbers[key]));
    writeFileSync(start, startingFiles(`test-${id}`, { console: id, name: 'Test (World)', title: 'TEST', code: '', sha1: '' }, { language: 'c' })['src/main.c']);
    const r = random(SEED + 5 + (colour ? 1 : 0));
    const held = Array.from({ length: 240 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    const eight = five => five << 3 | five >> 2;
    const word = c => (0xFF000000 | eight(c >> 10 & 31) << 16 | eight(c >> 5 & 31) << 8 | eight(c & 31)) >>> 0;
    for (const words of ['proof', 'proof&scroll=50']) {
      const { firsts, loudest } = await bothWays({ what: `the made-up ${machine.name} program${words === 'proof' ? '' : ' from a start point'}`, name: `made-up-${id}`, source: program, kit: GB, machine, cartridge: rom, words, held });
      if (words === 'proof') {
        check(new Set(firsts).size > 2, `the made-up ${machine.name} program: its picture, which scrolls`);
        check(loudest > 20, `the made-up ${machine.name} program: its four channels' sound, as loud as ${loudest} of the console's steps`);
      }
    }
    // what a new game shows: on a Game Boy Color blue, and green while a button is held, and on a Game Boy light and dark
    const [plain, pressed] = colour ? [word(0x7C00), word(0x03E0)] : [word(0x5294), word(0x294A)];
    const { firsts } = await bothWays({ what: `the ${machine.name} starting point`, name: `start-${id}`, source: start, kit: GB, machine, cartridge: rom, words: 'proof', held });
    const wrong = held.findIndex((buttons, n) => firsts[n] !== (buttons ? pressed : plain));
    check(wrong < 0, `the ${machine.name} starting point: ${colour ? 'blue, and green' : 'light, and dark'} while a button is held${wrong < 0 ? '' : `, but not frame ${wrong}`}`);
    // the made-up program built for the computer from its own module, as a game of twins on the Game Boy is (lib/c.mjs)
    await bothWays({ what: `the made-up ${machine.name} program, from its module`, name: `made-up-${id}-module`, source: program, kit: GB, machine, cartridge: rom, words: 'proof', held, module: true });
    // the same program with its sprite moved two pixels a step and its first square a step quieter, on the computer
    // only: found in the picture and in the sound
    const loud = 'w(T_nr12, 0xFF12, 0xF3);', text = readFileSync(program, 'utf8');
    check(text.includes(loud), `the made-up ${machine.name} program has the line the test writes another way`);
    const other = join(work, `made-up-${id}-other.c`), moved = { ...numbers, MOVED: 2 };
    writeFileSync(other, readFileSync(fileURLToPath(new URL('../made-up-gb.c', import.meta.url)), 'utf8').replace(/@([A-Z_]+)@/g, (_, key) => moved[key]).replace(loud, 'w(T_nr12, 0xFF12, 0xE3);'));
    await bothWays({ what: `the made-up ${machine.name} program written another way on the computer`, name: `made-up-${id}-other`, source: program, forComputer: other, kit: GB, machine, cartridge: rom, words: 'proof', held, differs: true });
  }

  // the Nintendo DS kit in C (kit/nds/c/), its two processors' programs side by side under kit_run: the made-up program
  // test:real-nds proves on melonDS, with its buttons, touch screen and sound (made-up-nds.c), and the seven programs
  // test:nds-kit proves there, each with its own made-up cartridge (nds-kit/): the video memory's banks and text
  // backgrounds, sprites, the processors talking, interrupts and timers, DMA, the divider and square root, and the
  // cartridge slot. Each is the same both ways with the touched screen touched now and then, the made-up program from
  // its own module too, and that program with its touch two pixels further and its sound a step higher on the computer
  // only has to be found.
  console.log('\nThe Nintendo DS kit in C');
  {
    const NDS = cKit('nds'), machine = CONSOLES.nds, here = path => fileURLToPath(new URL(path, import.meta.url));
    const r = random(SEED + 10);
    const held = Array.from({ length: 240 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    // the lower screen touched a while at a time, anywhere on it, and let go
    let now = null;
    const touches = Array.from({ length: held.length }, (_, n) => (n % 17 === 0 ? (now = r.chance(0.5) ? { x: r.int(256), y: r.int(192) } : null) : now));
    const written = (name, file, numbers) => {
      const path = join(work, `${name}.c`);
      writeFileSync(path, readFileSync(here(file), 'utf8').replace(/@([A-Z_0-9]+)@/g, (_, key) => String(numbers[key])));
      return path;
    };
    const highFirst = '(place >> 24) << 8 | ((place >> 16) & 0xFF) << 16 | ((place >> 8) & 0xFF) << 24';
    const madeUp = madeUpNds(), program = written('made-up-nds', '../made-up-nds.c', { MOVED: 1, TIMER: NDS_TIMER });
    const programs = [
      ['the made-up Nintendo DS program, its buttons, touch screen and sound', 'made-up-nds', program, madeUp],
      ['text backgrounds from the video memory\'s banks', 'nds-backgrounds', written('nds-backgrounds', '../nds-kit/backgrounds.c', { FLIP: '<< 10', FRONT: '0x0104' }), madeUpNdsBackgrounds()],
      ['sprites on both engines', 'nds-sprites', written('nds-sprites', '../nds-kit/sprites.c', { SETUP: setupInC(), FLIP: '0x1000', SPRITE1: '0x0801' }), madeUpNdsSprites()],
      ['the two processors talking', 'nds-ipc', written('nds-ipc', '../nds-kit/ipc.c', { WRAMCNT: '0' }), madeUpNdsIpc()],
      ['interrupts and timers', 'nds-irq', written('nds-irq', '../nds-kit/interrupts.c', { TIMER0: '0x00C3FC00' }), madeUpNdsIrq()],
      ['DMA', 'nds-dma', written('nds-dma', '../nds-kit/dma.c', { REVERSE: '0x80200020' }), madeUpNdsDma()],
      ['the divider and square root', 'nds-math', written('nds-math', '../nds-kit/math.c', { HIGH: 'frames - 100' }), madeUpNdsMath()],
      ['the cartridge slot', 'nds-cart', written('nds-cart', '../nds-kit/cart.c', { PLACE: highFirst }), madeUpNdsCart()],
    ];
    for (const [what, name, source, { rom }] of programs) {
      const { frames, firsts, loudest } = await bothWays({ what, name, source, kit: NDS, machine, cartridge: rom, words: 'proof', held, touches });
      if (source !== program) continue;
      check(new Set(firsts).size > 1, `${what}: its picture changes as it plays`);
      check(loudest > 20, `${what}: heard, as loud as ${loudest} of the console's steps`);
      // and the touches reach it both ways: untouched, it draws something else
      const untouched = await bothWays({ what: `${what}, never touched`, name: `${name}-untouched`, source, kit: NDS, machine, cartridge: rom, words: 'proof', held });
      check(!untouched.frames.equals(frames), `${what}: the touches change what it draws, so the program for the computer gives them as the page does`);
    }
    await bothWays({ what: 'the made-up Nintendo DS program, from its module', name: 'made-up-nds-module', source: program, kit: NDS, machine, cartridge: madeUp.rom, words: 'proof', held, touches, module: true });
    const other = written('made-up-nds-other', '../made-up-nds.c', { MOVED: 2, TIMER: NDS_TIMER + 8 });
    await bothWays({ what: 'the made-up Nintendo DS program written another way on the computer', name: 'made-up-nds-other', source: program, forComputer: other, kit: NDS, machine, cartridge: madeUp.rom, words: 'proof', held, touches, differs: true });
  }

  // The player's disc from a file (kit/c/host-disc.c), next to the page's own reader (kit/copy/disc.js): a small
  // program opens each made-up disc as a program for a computer does and writes its sectors as the drive reads them
  // (disc-read.c), and the same file is read as the page reads it. What the game is told of the disc, and every byte
  // of every sector, has to be the same, the sync, header, subheader, EDC and ECC an ISO leaves out among them
  console.log('\nThe player\'s disc from a file, on a computer and as the page reads it');
  {
    const base = name => join(C_BASE, name), discs = join(work, 'discs');
    mkdirSync(join(discs, 'tracks'), { recursive: true });
    const readerSources = [fileURLToPath(new URL('./disc-read.c', import.meta.url)), base('kit.c'), base('pause.c'), base('disc.c'), base('host.c'), base('host-disc.c'), base('host-unpack.c')];
    const reader = buildNative(readerSources, exe('disc-read'), { folders: [C_BASE] });
    const read = (path, runs = [], program = reader) => {
      const out = join(work, 'disc-read.out');
      const ran = spawnSync(program, [path, out, ...(runs === 'all' ? ['all'] : runs.flat().map(String))], { encoding: 'utf8', env: { ...process.env, ASAN_OPTIONS: 'detect_leaks=0', UBSAN_OPTIONS: 'halt_on_error=1:print_stacktrace=1' } });
      const lines = start => ran.stdout.split('\n').filter(line => line.startsWith(start)).map(line => line.slice(start.length).trim());
      return { status: ran.status, signal: ran.signal, stderr: ran.stderr, found: Number(lines('found:')[0]), problem: lines('problem:')[0] ?? null, kind: lines('kind:')[0], sectors: Number(lines('sectors:')[0]), layerBreak: Number(lines('layer break:')[0]), tracks: lines('track:'), bytes: () => readFileSync(out) };
    };
    // a disc whole, in runs of 97 sectors so runs start and end partway through whatever the file keeps
    const whole = sectors => Array.from({ length: Math.ceil(sectors / 97) }, (_, n) => [n * 97, 97]);
    const same = async (what, path, runs = null) => {
      const theirs = await pageDisc(path);
      const ours = read(path, runs ?? whole(theirs.sectors));
      const tracks = theirs.tracks.map(t => `${t.number} ${t.type} ${t.first} ${t.pregap} ${t.sectors}`);
      const layout = ours.found === 1 && ours.kind === theirs.kind && ours.sectors === theirs.sectors && ours.layerBreak === theirs.layerBreak && ours.tracks.join('; ') === tracks.join('; ');
      const pieces = [];
      for (const [lba, count] of runs ?? whole(theirs.sectors)) pieces.push(Buffer.from(await theirs.read(lba, count)));
      await theirs.close();
      const expected = Buffer.concat(pieces), got = ours.found === 1 ? ours.bytes() : Buffer.alloc(0);
      let differs = -1;
      if (!expected.equals(got)) for (differs = 0; differs < expected.length && expected[differs] === got[differs];) differs++;
      const size = theirs.kind === 'cd' ? 2352 : 2048;
      check(layout, `${what}: the game is told the same of it, a ${theirs.kind} of ${theirs.sectors.toLocaleString('en-US')} sectors, ${tracks.join('; ')}${layout ? '' : `, but on the computer ${ours.kind} ${ours.sectors}, ${ours.tracks.join('; ')} ${ours.problem ?? ''}`}`);
      check(differs < 0, `${what}: ${(expected.length / size).toLocaleString('en-US')} sectors read are the same, ${expected.length.toLocaleString('en-US')} bytes${differs < 0 ? '' : `, but not sector ${Math.floor(differs / size)}, at its byte ${differs % size}`}`);
      return { theirs, ours };
    };
    const put = (name, bytes) => { writeFileSync(join(discs, name), bytes); return join(discs, name); };
    const fill = (bytes, seed) => { for (let i = 0, x = seed; i < bytes.length; i++) bytes[i] = (x = (Math.imul(x, 1103515245) + 12345) >>> 0) >>> 24; return bytes; };

    // an ISO of a PlayStation's CD, whose sectors are made again as Mode 2 Form 1, and of any other, as Mode 1
    const iso = madeUpPs2Disc({ console: 'ps1', sectors: 200, files: { 'DATA.BIN': fill(Buffer.alloc(60000), 7) } });
    await same('an ISO of a PlayStation\'s CD', put('ps1.iso', iso));
    const plain = Buffer.from(iso);
    plain.fill(0x20, 16 * 2048 + 8, 16 * 2048 + 40);
    plain.write('MADE UP', 16 * 2048 + 8);
    await same('an ISO of another console\'s CD', put('plain.iso', plain));
    // a BIN by itself, in each mode, and a BIN with its .cue
    await same('a BIN in Mode 2 with no .cue', put('mode2.bin', toRaw(iso, 2)));
    await same('a BIN in Mode 1 with no .cue', put('mode1.bin', toRaw(plain, 1)));
    for (const [what, name, made] of [['the PlayStation test\'s disc, a BIN and its .cue', 'made-up-cd', await madeUpCdDisc('made-up-cd')], ['the PlayStation test\'s disc with XA sound and a track of audio', 'made-up-cd-sound', await madeUpCdSoundDisc('made-up-cd-sound')]]) {
      put(`${name}.bin`, made.bin);
      await same(what, put(`${name}.cue`, made.cue));
    }
    // a .cue of every kind of track it can name, in three files, one in a folder beside it: data kept as 2048 bytes a
    // sector in each mode, Mode 2 kept without its sync and header, and as Form 2's 2324, sound with a pregap the file
    // keeps and one it doesn't, a gap after a track, and sound kept with its bytes the other way round
    put('kinds-data.bin', Buffer.concat([iso.subarray(0, 40 * 2048), toRaw(iso.subarray(0, 30 * 2048), 2).subarray(0, 30 * 2352).filter((_, i) => i % 2352 >= 16), fill(Buffer.alloc(20 * 2324), 11)]));
    put('tracks/kinds-sound.bin', madeUpSound(90));
    put('kinds-swapped.bin', madeUpSound(25).swap16());
    const msf = n => [Math.floor(n / 4500), Math.floor(n / 75) % 60, n % 75].map(part => String(part).padStart(2, '0')).join(':');
    const kinds = put('kinds.cue', [
      'FILE "kinds-data.bin" BINARY', '  TRACK 01 MODE1/2048', '    INDEX 01 00:00:00', '  TRACK 02 MODE2/2336', `    INDEX 01 ${msf(40)}`, '  TRACK 03 MODE2/2324', `    INDEX 01 ${msf(70)}`, '    POSTGAP 00:00:10',
      'FILE "tracks/kinds-sound.bin" BINARY', '  TRACK 04 AUDIO', '    PREGAP 00:02:00', '    INDEX 00 00:00:00', `    INDEX 01 ${msf(30)}`, '  TRACK 05 AUDIO', `    INDEX 01 ${msf(60)}`,
      'file kinds-swapped.bin motorola', '  track 06 audio', '    index 01 00:00:00', ''].join('\r\n'));
    const { theirs } = await same('a .cue of every kind of track, in three files', kinds);
    check(theirs.tracks.length === 6 && theirs.tracks[3].pregap === 180 && theirs.tracks[2].sectors === 30, `a .cue of every kind of track: six tracks, the fourth with a pregap of 180 sectors, 150 the file doesn't keep and 30 it does, and the third with the gap after it: ${JSON.stringify(theirs.tracks[3])}`);

    // a DVD, and one of two layers and more than 4 GB, as a file with nothing behind most of it: the sectors where it
    // starts, each side of 4 GB, where its second layer starts, and its last ones
    // some of it noise, some sound and some words, so a CHD of it packs some hunk with each codec
    const dvd = madeUpPs2Disc({ dvd: true, sectors: 1200, files: { 'DATA.BIN': fill(Buffer.alloc(300000), 3), 'SOUND.BIN': madeUpSound(80), 'WORDS.TXT': Buffer.from('A DISC OF THE PROJECT\'S OWN, MADE UP. '.repeat(4000)) } });
    await same('an ISO of a DVD', put('dvd.iso', dvd));
    const gcDisc = gcProgram.madeUpGameCubeDisc().image;
    await same('a GameCube disc (GCM)', put('made-up.gcm', gcDisc));
    await same('a GameCube disc ending partway through its last sector', put('made-up-part.gcm', gcDisc.subarray(0, gcDisc.length - 500)));
    const big = join(discs, 'big.iso'), SECTORS = 2400000, GB4 = 2 ** 32 / 2048;
    const disc = madeUpPs2Disc({ dvd: true, sectors: SECTORS, path: big });
    for (const lba of [GB4 - 2, GB4 - 1, GB4, GB4 + 1, GB4 + 5000, SECTORS - 3, SECTORS - 1]) disc.place(lba, fill(Buffer.alloc(2048), lba));
    // the file system keeps only what was written, or the disc isn't tried: it would take 4.9 GB
    const taken = statSync(big).blocks * 512;
    if (taken > 2 ** 28) console.log(`  not tried: a disc of more than 4 GB, as this file system keeps all ${(taken / 2 ** 30).toFixed(1)} GB of it`);
    else {
      const far = await same('an ISO of a DVD of more than 4 GB', big, [[0, 40], [GB4 - 4, 12], [GB4 + 4998, 4], [SECTORS - 4, 9]]);
      const got = far.ours.bytes(), at = (40 + 4) * 2048, wanted = fill(Buffer.alloc(2048), GB4);
      check(statSync(big).size > 2 ** 32 && got.subarray(at, at + 2048).equals(wanted), `an ISO of a DVD of more than 4 GB: ${(statSync(big).size / 2 ** 30).toFixed(1)} GB, and the sector at 4 GB is the one written there, not one from the file's start`);
    }
    rmSync(big, { force: true });

    // what isn't opened: a file a .cue names by a path that leaves its folder, though the file is there to be read
    put('../outside.bin', toRaw(iso, 2));
    for (const [what, name] of [['with ..', '../outside.bin'], ['with .. after a folder', 'tracks/../../outside.bin'], ['from the top of the computer', join(work, 'outside.bin')], ['with a drive\'s letter', 'C:\\outside.bin'], ['with .. and the other slash', '..\\outside.bin']]) {
      const cue = put('leaves.cue', `FILE "${name}" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n`);
      const ours = read(cue, [[0, 1]]), theirs = await openDisc(cue);
      await theirs?.close();
      check(ours.found === -1 && /isn't beside it/.test(ours.problem ?? '') && (theirs === null || name.includes(':\\') || name.startsWith('..\\')), `a .cue that names a file ${what} is refused, and the file is never opened: ${ours.problem}`);
    }
    // and beside it, the same file is read
    put('beside.bin', toRaw(iso, 2));
    const beside = read(put('beside.cue', 'FILE "beside.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n'), [[0, 1]]);
    check(beside.found === 1 && beside.sectors === 200, 'a .cue that names the same file beside it is read');
    // a .cue whose file has gone, a file that isn't a disc, and the kinds that aren't read yet
    let ours = read(put('gone.cue', 'FILE "gone.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n'));
    check(ours.found === -1 && ours.problem?.includes('gone.bin'), `a .cue whose file has gone is said: ${ours.problem}`);
    ours = read(put('nothing.bin', fill(Buffer.alloc(70000), 5)));
    check(ours.found === 0 && ours.problem === null, 'a file that isn\'t a disc is no disc, and nothing is said to be wrong, so a program can read it as a cartridge\'s copy');
    // The same discs packed, each read as the page reads it, with its own decoders: a CSO of each version and a ZSO; a
    // CHD of a DVD with every codec, a hunk kept as it is and one kept as another's; the older versions' CHDs; and CHDs
    // of a CD with every CD codec, every kind of track a CHD names, its pregaps and gaps, in hunks whose lengths take
    // two bytes and three, and as an older version
    console.log('\nThe player\'s disc packed, on a computer and as the page unpacks it');
    await same('a CSO of version 1, deflated', put('dvd.cso', writeCso(dvd)));
    await same('a CSO of version 2, its blocks deflated and packed with LZ4 in turn, four bytes apart', put('dvd2.cso', writeCso(dvd, { version: 2, align: 2 })));
    await same('a ZSO, packed with LZ4', put('dvd.zso', writeCso(dvd, { format: 'zso' })));
    await same('a CSO of a PlayStation\'s CD, in blocks of 4 KB', put('ps1.cso', writeCso(iso, { blockSize: 4096 })));
    const dvdChd = writeChd(dvd, { hunkBytes: 8192, unitBytes: 2048, codecs: ['lzma', 'zlib', 'huff', 'flac'], metadata: [['DVD ', '']] });
    check(Object.keys(dvdChd.used).sort().join() === 'flac,huff,lzma,none,self,zlib', `a CHD of a DVD tries every codec and way of keeping a hunk: ${JSON.stringify(dvdChd.used)}`);
    await same('a CHD of a DVD, its hunks packed with LZMA, zlib, Huffman and FLAC', put('dvd.chd', dvdChd));
    const dvd4 = writeChdV4(dvd, { metadata: [['DVD ', '']] });
    await same('a version 4 CHD of a DVD, its hunks deflated, kept as they are, eight bytes again and again, and kept as another', put('dvd4.chd', dvd4));
    await same('a version 3 CHD of a DVD', put('dvd3.chd', asVersion3(dvd4)));
    await same('a CHD with no codec, a hunk of zeros kept nowhere', put('plain.chd', unpackedChd(dvd, 4096)));
    const sound = madeUpSound(40), cd = cdFrames([{ type: 'MODE2_RAW', sectors: toRaw(iso, 2) }, { type: 'AUDIO', sectors: sound, pregap: 10 }]);
    const cdChd = writeChd(cd.data, { metadata: cd.metadata });
    check(Object.keys(cdChd.used).sort().join() === 'cdfl,cdlz,cdzl,none', `a CHD of a CD tries every CD codec: ${JSON.stringify(cdChd.used)}`);
    await same('a CHD of a CD, its sectors\' sync and ECC left out and made again, and its sound the right way round', put('cd.chd', cdChd));
    await same('the same in hunks of 32 frames, whose lengths take three bytes', put('cd-large.chd', writeChd(cd.data, { hunkBytes: 32 * 2448, metadata: cd.metadata })));
    await same('a version 4 CHD of a CD, its tracks said as older ones say them', put('cd4.chd', writeChdV4(cd.data, { hunkBytes: 8 * 2448, metadata: cd.metadata.map(([, words]) => ['CHTR', words]) })));
    // every kind of track a CHD names, each frame keeping that kind's bytes, said in the order of the last first
    const trackKinds = [
      { type: 'MODE1', size: 2048, bytes: fill(Buffer.alloc(30 * 2048), 21) },
      { type: 'MODE1_RAW', size: 2352, bytes: toRaw(plain.subarray(0, 20 * 2048), 1) },
      { type: 'MODE2_FORM1', size: 2048, bytes: fill(Buffer.alloc(12 * 2048), 22) },
      { type: 'MODE2_FORM2', size: 2324, bytes: fill(Buffer.alloc(13 * 2324), 23), postgap: 7 },
      { type: 'MODE2', size: 2336, bytes: toRaw(iso.subarray(0, 9 * 2048), 2).filter((_, i) => i % 2352 >= 16) },
      { type: 'MODE2_FORM_MIX', size: 2336, bytes: fill(Buffer.alloc(11 * 2336), 24) },
      { type: 'MODE2_RAW', size: 2352, bytes: toRaw(iso.subarray(0, 15 * 2048), 2) },
      { type: 'AUDIO', size: 2352, bytes: madeUpSound(25), pregap: 30 },
      { type: 'AUDIO', size: 2352, bytes: Buffer.concat([Buffer.alloc(10 * 2352), madeUpSound(17)]), pregap: 10, stored: true },
    ];
    const everyKind = await same('a CHD of a CD of every kind of track a CHD names', put('kinds.chd', writeChd(...cdOf(trackKinds))));
    check(everyKind.theirs.tracks.length === 9 && everyKind.theirs.tracks[7].pregap === 30 && everyKind.theirs.tracks[3].sectors === 20, `a CHD of a CD of every kind of track: nine, the eighth with a pregap the CHD doesn't keep, the fourth with a gap after it: ${JSON.stringify(everyKind.theirs.tracks.slice(3, 4))}`);

    // What's broken is said, and nothing is read outside what the file holds. Each is read to its end on the computer,
    // and as the page reads it, which refuses it too unless said
    const refused = async (what, name, bytes, says, { page = true } = {}) => {
      const path = put(name, bytes), ours = read(path, 'all');
      let pageSaid = 'not tried', theirs = null;
      if (page) {
        try {
          theirs = await pageDisc(path);
          for (let lba = 0; theirs && lba < theirs.sectors; lba += 64) await theirs.read(lba, 64);
          pageSaid = 'nothing';
        } catch (error) {
          pageSaid = error.message;
        } finally {
          await theirs?.close();
        }
      }
      const fine = ours.status === 0 && !ours.signal && ours.found !== 1 || (ours.found === 1 && ours.problem);
      check(fine && says.test(ours.problem ?? '') && (!page || pageSaid !== 'nothing'), `${what}: ${ours.problem ?? ours.stderr.trim().split('\n')[0]}${page ? `; the page: ${pageSaid}` : ''}`);
    };
    const at = (bytes, change) => { const copy = Buffer.from(bytes); change(copy); return copy; };
    const mapAt = Number(dvdChd.readBigUInt64BE(40));
    await refused('a CHD whose map isn\'t what it was', 'map.chd', at(dvdChd, b => { b[mapAt + 11] ^= 1; }), /map isn't what it was/);
    await refused('a CHD with a byte of a packed hunk changed', 'hunk.chd', at(dvdChd, b => { b[124 + 40] ^= 0x10; }), /hunk|LZMA|deflate|Huffman|FLAC/);
    await refused('a CHD cut short', 'short.chd', dvdChd.subarray(0, Math.floor(dvdChd.length * 0.6)), /CHD|disc/);
    await refused('a CHD that holds only changes to another', 'parent.chd', at(dvdChd, b => { b[110] = 1; }), /parent/);
    await refused('a CHD of a version that doesn\'t exist', 'six.chd', at(dvdChd, b => { b.writeUInt32BE(6, 12); }), /version/);
    await refused('a CHD packed with zstd, which isn\'t undone here or in a browser', 'zstd.chd', at(dvdChd, b => { b.write('zstd', 20, 'latin1'); }), /zstd/);
    await refused('a CHD packed with a codec that doesn\'t exist', 'abcd.chd', at(dvdChd, b => { b.write('abcd', 20, 'latin1'); }), /abcd/);
    await refused('a CHD of a CD in hunks that aren\'t whole frames', 'frames.chd', at(dvdChd, b => { b.write('cdlz', 16, 'latin1'); }), /whole frames/);
    // a version 4 hunk kept as it is with its CRC changed: MAME's reader checks it, and so does this one, where the
    // page's doesn't yet
    const raw4 = Array.from({ length: dvd4.readUInt32BE(24) }, (_, n) => n).find(n => dvd4[108 + n * 16 + 15] === 2);
    await refused('a version 4 CHD with a hunk that isn\'t what its CRC says', 'crc4.chd', at(dvd4, b => { b[108 + raw4 * 16 + 9] ^= 1; }), /isn't what it was/, { page: false });
    // a list of what it says of itself that comes back to where it started, which the page would follow for ever
    const metaAt = Number(dvd4.readBigUInt64BE(36));
    await refused('a CHD whose metadata goes round in a circle', 'circle.chd', at(dvd4, b => { b.writeUIntBE(metaAt, metaAt + 10, 6); }), /goes round/, { page: false });
    const cso = writeCso(dvd), first = cso.readUInt32LE(24);
    await refused('a CSO with a byte of a block changed', 'block.cso', at(cso, b => { b[first + 3] ^= 0xFF; }), /deflate/);
    await refused('a CSO whose blocks have a size no block has', 'size.cso', at(cso, b => { b.writeUInt32LE(3000, 16); }), /size they can't have/);
    await refused('a CSO of a version that doesn\'t exist', 'three.cso', at(cso, b => { b[20] = 3; }), /version/);
    await refused('a CSO whose block ends before it starts', 'backwards.cso', at(cso, b => { b.writeUInt32LE(first - 1, 28); }), /ends before it starts/);
    const zso = writeCso(dvd, { format: 'zso' });
    await refused('a ZSO with an LZ4 block that reaches back before it starts', 'back.zso', at(zso, b => { b.set([0x00, 0x05, 0x00], zso.readUInt32LE(24)); }), /LZ4/);

    // And files broken at random, a few bytes changed or cut short, each read to its end by the same program built to
    // stop at once at any read or write outside its memory and any arithmetic C leaves undefined. Where the computer's
    // compiler can't build it so, it isn't tried, and says so
    let checked = null;
    try {
      checked = buildNative(readerSources, exe('disc-read-checked'), { folders: [C_BASE], computerFlags: ['-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer', '-g'] });
    } catch (error) {
      console.log(`  not tried: files broken at random, as this compiler can't check its reads: ${error.message.split('\n')[0].slice(0, 200)}`);
    }
    if (checked) {
      const r = random(SEED + 9), wrong = [];
      let tries = 0, said = 0;
      for (const [name, bytes] of [['cd.chd', cdChd], ['dvd.chd', dvdChd], ['dvd4.chd', dvd4], ['dvd2.cso', writeCso(dvd, { version: 2, align: 2 })], ['dvd.zso', zso]]) {
        for (let k = 0; k < 60; k++) {
          const broken = Buffer.from(r.chance(0.2) ? bytes.subarray(0, r.int(bytes.length)) : bytes);
          for (let flips = 1 + r.int(8); flips > 0 && broken.length; flips--) {
            // a header or a map as often as the rest
            const place = r.chance(0.3) ? r.int(Math.min(256, broken.length)) : r.chance(0.3) && name.endsWith('.chd') && mapAt < broken.length ? mapAt + r.int(broken.length - mapAt) : r.int(broken.length);
            broken[place] ^= 1 << r.int(8);
          }
          const ran = read(put(`broken-${name}`, broken), 'all', checked);
          tries++;
          if (ran.problem || ran.found === -1) said++;
          if (ran.status !== 0 || ran.signal) wrong.push(`${name} #${k}: ${ran.signal ?? ran.status} ${ran.stderr.split('\n').find(line => /ERROR|runtime error/.test(line)) ?? ''}`);
        }
      }
      check(wrong.length === 0, `${tries} files broken at random, read to their ends with every read and write checked: none read or wrote outside its memory, and ${said} were said to be broken${wrong.length ? `, but ${wrong.slice(0, 3).join('; ')}` : ''}`);
    }

  }

  // The PlayStation's kit, built for the computer from each game's module, as a game on the PlayStation is (lib/c.mjs,
  // FROM_MODULE), with the kit and the game in the module: five of the programs test:ps1-kit proves against the
  // console's emulator, with the same Dreamports in C (../ps1-kit/), the GPU's square moving, polygons, lines and
  // textures moving each frame, the sound chip's voices keyed on and off, each of the pad's buttons held in turn, and
  // the root counters and the V-blank taken as interrupts. Every frame's picture and every sample of sound has to be
  // the same, and the sound program written another way on the computer found, in its picture and its sound
  console.log('\nThe PlayStation\'s kit, from its module, on a computer and as WebAssembly');
  {
    const PS1 = cKit('ps1'), machine = CONSOLES.ps1, FRAMES = 300;
    const written = (name, text) => {
      const source = join(work, `${name}.c`);
      writeFileSync(source, text);
      return source;
    };
    const still = Array.from({ length: FRAMES }, () => 0), buttons = heldOf(padRecording(FRAMES), machine, FRAMES);
    const sound = written('ps1-sound', soundDreamport());
    for (const [what, name, source, held] of [
      ['the GPU\'s square, moving each frame', 'ps1-gpu', written('ps1-gpu', gpuDreamport()), still],
      ['polygons, lines and textures, moving each frame', 'ps1-draw', written('ps1-draw', drawDreamport()), still],
      ['the sound chip, its voices keyed on and off', 'ps1-sound', sound, still],
      ['the pad, each button held in turn', 'ps1-pad', written('ps1-pad', padDreamport()), buttons],
      ['the root counters and the V-blank, taken as interrupts', 'ps1-clock', written('ps1-clock', clockDreamport()), still],
    ]) {
      const played = await bothWays({ what: `${what}, from its module`, name, source, kit: PS1, machine, cartridge: Buffer.from('PS1'), words: 'proof', held, anySize: true, module: true });
      check(pictures(played.frames) > 1, `${what}: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
      if (source === sound) check(played.loudest > 50, `${what}: heard, as loud as ${played.loudest} of the proof tools' steps`);
    }
    // the voice of noise never keyed on, and the bar a shade off, on the computer only
    const bar = `0x60000000 | 0x${PS1_SOUND.BAR.toString(16).toUpperCase()}`, other = written('ps1-sound-other', soundDreamport([['0x641D88, 0x8,', '0x641D88, 0x0,'], [bar, `${bar.slice(0, -1)}8`]]));
    check(readFileSync(other, 'utf8') !== readFileSync(sound, 'utf8') && !readFileSync(other, 'utf8').includes(bar), 'the sound program has the lines the test writes another way');
    const found = await bothWays({ what: 'the sound program written another way on the computer, from its module', name: 'ps1-sound-other', source: sound, forComputer: other, kit: PS1, machine, cartridge: Buffer.from('PS1'), words: 'proof', held: still, anySize: true, module: true, differs: true });
    check(found.wrongFrame === 0 && found.wrongSound >= 98 && found.wrongSound <= 102, `the sound program written another way: found at once in the picture, and where the noise starts in the sound, at frame ${found.wrongSound}`);
  }

  // The PlayStation's kit reading a disc, on a computer and as WebAssembly: the two made-up discs test:ps1-kit proves
  // against the console's emulator, with the same Dreamport (../ps1-kit/cd.c). The first gives the drive a script of
  // commands and draws every answer and each sector's sum; the second streams XA sound and plays a track of audio.
  // Every frame's picture and every sample of sound has to be the same
  console.log('\nA game that reads its disc, on a computer and as WebAssembly');
  {
    const PS1 = cKit('ps1'), machine = CONSOLES.ps1;
    const written = (name, script) => {
      const source = join(work, `${name}.c`);
      writeFileSync(source, cdDreamport({ script }));
      return source;
    };
    const held = Array.from({ length: 300 }, () => 0), discs = join(work, 'discs');
    // and the same two discs packed: the first as a CSO, its blocks deflated and packed with LZ4 in turn, and as a ZSO,
    // from the data its BIN keeps of each sector; the second, with its XA sound and its track of audio and that
    // track's pregap, as a CHD of a CD packed with every CD codec
    const bin = readFileSync(join(discs, 'made-up-cd.bin')), image = Buffer.alloc(bin.length / 2352 * 2048);
    for (let lba = 0; lba < bin.length / 2352; lba++) bin.copy(image, lba * 2048, lba * 2352 + 24, lba * 2352 + 24 + 2048);
    writeFileSync(join(discs, 'made-up-cd.cso'), writeCso(image, { version: 2 }));
    writeFileSync(join(discs, 'made-up-cd.zso'), writeCso(image, { format: 'zso' }));
    const soundBin = readFileSync(join(discs, 'made-up-cd-sound.bin')), data = soundBin.length / 2352 - CD_SOUND.PREGAP - CD_SOUND.AUDIO_SECTORS;
    const soundCd = cdFrames([{ type: 'MODE2_RAW', sectors: soundBin.subarray(0, data * 2352) }, { type: 'AUDIO', sectors: soundBin.subarray(data * 2352), pregap: CD_SOUND.PREGAP }]);
    const soundChd = writeChd(soundCd.data, { metadata: soundCd.metadata });
    writeFileSync(join(discs, 'made-up-cd-sound.chd'), soundChd);
    check(['cdfl', 'cdlz', 'cdzl'].every(codec => soundChd.used[codec]), `the disc with XA sound as a CHD packs hunks with every CD codec: ${JSON.stringify(soundChd.used)}`);
    for (const [what, name, script, file, module = false] of [
      ['the PlayStation test\'s disc', 'made-up-cd', cdScript(), 'made-up-cd.cue'],
      ['the PlayStation test\'s disc with XA sound and a track of audio', 'made-up-cd-sound', cdSoundScript(), 'made-up-cd-sound.cue'],
      ['the PlayStation test\'s disc as a CSO', 'made-up-cd', cdScript(), 'made-up-cd.cso'],
      ['the PlayStation test\'s disc as a ZSO', 'made-up-cd', cdScript(), 'made-up-cd.zso'],
      ['the PlayStation test\'s disc with XA sound and a track of audio, as a CHD', 'made-up-cd-sound', cdSoundScript(), 'made-up-cd-sound.chd'],
      // as a game on the PlayStation is built for a computer from its module (lib/c.mjs, FROM_MODULE), with its kit
      // and its disc's pauses in it, and the host reading the disc for it
      ['the same, built for the computer from its module, turned into C by wasm2c', 'made-up-cd-sound', cdSoundScript(), 'made-up-cd-sound.chd', true],
    ]) {
      const played = await bothWays({ what, name: `disc-${file.replace(/\W/g, '-')}${module ? '-module' : ''}`, source: written(`disc-${name}`, script), kit: PS1, machine, words: 'proof', held, disc: join(discs, file), anySize: true, module });
      check(played.served > 0 && played.again > 0 && played.went === played.again, `${what}: the game asked for ${played.served} sectors, paused partway through a frame ${played.again} times as WebAssembly until the page gave them, and ${played.went} times on the computer, where they come from the file`);
      if (name === 'made-up-cd-sound') check(played.loudest > 50, `${what}: its sound is heard, as loud as ${played.loudest} of the proof tools' steps`);
      else check(new Set(played.firsts).size > 1, `${what}: its picture changes as the drive answers`);
    }
  }

  // The Super Nintendo's kit, built for the computer from each game's module, as a game on the Super Nintendo is
  // (lib/c.mjs, FROM_MODULE): the ten programs test:snes-kit proves against Snes9x, each with its made-up cartridge and
  // the same Dreamport in C (../snes-kit/), the picture, sprites, colour maths, modes 0 to 4, mode 7, HDMA, splits from
  // the IRQ, high resolution, the picture unit's status, and music from the sound processor. Every frame's picture and
  // every sample of sound has to be the same, and the music program written another way on the computer found, in its
  // picture and its sound
  console.log('\nThe Super Nintendo\'s kit, from its module, on a computer and as WebAssembly');
  {
    // built as a game is, its own values above the console's 16 MB, as its C keeps the console's at their own addresses
    const kit = cKit('snes'), SNES = { ...kit, flags: kit.gameFlags }, machine = CONSOLES.snes, held = Array.from({ length: 300 }, () => 0);
    // a Dreamport with its program's numbers where the @ signs are, as test:snes-kit writes it, and `changes`
    const written = (name, file, data, changes = []) => {
      const source = join(work, `${name}.c`);
      let code = readFileSync(fileURLToPath(new URL(`../snes-kit/${file}`, import.meta.url)), 'utf8').replace(/@([A-Z_]+)@/g, (_, key) => `0x${data[key].toString(16).toUpperCase()}`);
      for (const [from, to] of changes) {
        check(code.includes(from), `snes-kit/${file} has the line the test writes another way, ${from}`);
        code = code.replace(from, to);
      }
      writeFileSync(source, code);
      return source;
    };
    for (const [what, file, data, made] of [
      ['two backgrounds scrolled, filled by DMA, the brightness stepped', 'main.c', PICTURE, madeUpPictureCartridge],
      ['128 sprites, every size, flipped, in front and behind', 'sprites.c', SPRITES, madeUpSpriteCartridge],
      ['windows and colour maths, the sub screen and the fixed colour', 'colour.c', COLOUR, madeUpColourCartridge],
      ['modes 0 to 4, offsets for each column, direct colours and mosaic', 'modes.c', MODES, madeUpModesCartridge],
      ['mode 7 turned a step each frame, its product read back', 'mode7.c', MODE7, madeUpMode7Cartridge],
      ['seven channels of HDMA at once', 'hdma.c', HDMA, madeUpHdmaCartridge],
      ['registers changed partway down the frame from the IRQ', 'raster.c', RASTER, madeUpRasterCartridge],
      ['modes 5 and 6, pseudo high resolution and interlace', 'hires.c', HIRES, madeUpHiresCartridge],
      ['the picture unit\'s status read back', 'status.c', STATUS, madeUpStatusCartridge],
      ['music from the sound processor, its program sent through the ports', 'sound.c', MUSIC, madeUpMusicCartridge],
    ]) {
      const name = `snes-${file.replace('.c', '')}`, cartridge = made().rom;
      const played = await bothWays({ what: `${what}, from its module`, name, source: written(name, file, data), kit: SNES, machine, cartridge, words: 'proof', held, anySize: true, module: true });
      if (file === 'sound.c') check(played.loudest > 50, `${what}: heard, as loud as ${played.loudest} of the proof tools' steps`);
      else check(pictures(played.frames) > 1, `${what}: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
    }
    // the noise slower and the backdrop a shade off, on the computer only
    const other = written('snes-sound-other', 'sound.c', MUSIC, [['(uint8_t)((count >> 1 & 0x1F) | 0x1C)', '(uint8_t)((count >> 1 & 0x1F) | 0x0C)'], ['snes_write(0x2122, 0x6B);', 'snes_write(0x2122, 0x6C);']]);
    const found = await bothWays({ what: 'the music program written another way on the computer, from its module', name: 'snes-sound-other', source: join(work, 'snes-sound.c'), forComputer: other, kit: SNES, machine, cartridge: madeUpMusicCartridge().rom, words: 'proof', held, anySize: true, module: true, differs: true });
    check(found.wrongFrame === 0, `the music program written another way: found at once in the picture, and in its sound from frame ${found.wrongSound}`);
  }

  // The PlayStation Portable's kit, built for the computer from each game's module, as a game on the PSP is (lib/c.mjs,
  // FROM_MODULE), with a game's own flags, its values above the console's memory: the five programs test:psp-kit
  // proves against PPSSPP, each with its made-up program as the copy and the same Dreamport in C: a square, a sound
  // thread and the time, with each button and way of the stick held in turn, the graphics chip's lists, two threads
  // waiting on semaphores and event flags, mutexes and callbacks, and the vector unit's sums on two threads. Every
  // frame's picture and every sample of sound has to be the same, and the first program written another way on the
  // computer found, in its picture and its sound
  console.log('\nThe PlayStation Portable\'s kit, from its module, on a computer and as WebAssembly');
  {
    const kit = cKit('psp'), PSP = { ...kit, flags: kit.gameFlags }, machine = CONSOLES.psp, FRAMES = 300;
    const written = (name, text) => {
      const source = join(work, `${name}.c`);
      writeFileSync(source, text);
      return source;
    };
    const still = Array.from({ length: FRAMES }, () => 0), buttons = heldOf(pspPadRecording(FRAMES), machine, FRAMES), first = madeUpPsp();
    for (const [what, name, program, dreamport, held] of [
      ['a square, a sound thread and the time, each button and way of the stick held in turn', 'psp-kit', first, pspDreamport, buttons],
      ['the graphics chip drawing its lists', 'psp-ge', madeUpPspGe(), geDreamport, still],
      ['two threads waiting for each other on semaphores and event flags', 'psp-sync', madeUpPspSync(), syncDreamport, still],
      ['mutexes, lightweight mutexes and callbacks', 'psp-mutex', madeUpPspMutex(), mutexDreamport, still],
      ['the vector unit\'s sums on two threads', 'psp-vfpu', madeUpPspVfpu(), vfpuDreamport, still],
    ]) {
      const played = await bothWays({ what: `${what}, from its module`, name, source: written(name, dreamport(program)), kit: PSP, machine, cartridge: program.elf, words: 'proof', held, module: true });
      check(pictures(played.frames) > 1, `${what}: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
      if (program === first) check(played.loudest > 50, `${what}: heard, as loud as ${played.loudest} of the proof tools' steps`);
    }
    // the square a shade off and the sound thread's first block handed over 64 samples' time late, on the computer only
    const other = written('psp-kit-other', pspDreamport(first, [['#define SQUARE 0x', '#define SQUARE 0x080000 + 0x'], ['  for (;;) {\n    sceAudioOutputBlocking', `  psp_time_pass(${Math.floor(222000000 * 64 / 44100)});\n  for (;;) {\n    sceAudioOutputBlocking`]]));
    const found = await bothWays({ what: 'the first program written another way on the computer, from its module', name: 'psp-kit-other', source: join(work, 'psp-kit.c'), forComputer: other, kit: PSP, machine, cartridge: first.elf, words: 'proof', held: buttons, module: true, differs: true });
    check(found.wrongFrame <= 1 && found.wrongSound <= 1, `the first program written another way: found where its square and its sound start, in the picture at frame ${found.wrongFrame} and in the sound at frame ${found.wrongSound}`);
  }

  // The Nintendo 64's kit, built for the computer from each game's module, as a game on the Nintendo 64 is (lib/c.mjs,
  // FROM_MODULE): the program test:n64-kit proves against Parallel N64, with its Dreamport in C (../n64-kit/main.c),
  // which runs both RSP microcodes copied from the cartridge — the square and the vector unit's check — and the
  // Nintendo 64 starting point. Every frame's picture and every sample of sound has to be the same, and the program
  // written another way on the computer found, in its picture and its sound
  console.log('\nThe Nintendo 64\'s kit, from its module, on a computer and as WebAssembly');
  {
    const N64 = cKit('n64'), machine = CONSOLES.n64, FRAMES = 300;
    const hex = value => `0x${(value >>> 0).toString(16).toUpperCase()}`;
    const microcode = madeUpN64Microcode();
    const numbers = { ...N64_KIT, LOAD: N64_LOAD, MICROCODE: microcode.address, MICROCODE_BYTES: microcode.bytes, VECTOR_AT: N64_VECTOR_AT, COMMANDS: null };
    const mainCode = readFileSync(fileURLToPath(new URL('../n64-kit/main.c', import.meta.url)), 'utf8')
      .replace('@COMMANDS@', N64_COMMANDS.map(hex).join(', '))
      .replace(/@([A-Z_]+)@/g, (_, key) => hex(numbers[key]));
    const source = join(work, 'n64-kit.c'), start = join(work, 'start-n64.c');
    writeFileSync(source, mainCode);
    writeFileSync(start, startingFiles('test-n64', { console: 'n64', name: 'Test N64 (World)', title: 'TEST', code: '', sha1: '' }, { language: 'c' })['src/main.c']);
    const cartridge = madeUpN64Cartridge();
    const still = Array.from({ length: FRAMES }, () => 0);
    const played = await bothWays({ what: 'the square and vector-unit check microcodes, from their module', name: 'n64-kit', source, kit: N64, machine, cartridge, words: 'proof', held: still, module: true });
    check(pictures(played.frames) > 1, `the square and vector-unit check microcodes: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
    const r = random(SEED + 12);
    const startHeld = Array.from({ length: 60 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    const started = await bothWays({ what: 'the Nintendo 64 starting point, from its module', name: 'start-n64', source: start, kit: N64, machine, cartridge, words: 'proof', held: startHeld, module: true });
    check(pictures(started.frames) === 2, `the Nintendo 64 starting point: blue, and green while a button is held, ${pictures(started.frames)} pictures`);
    // the square a shade off and a tone in place of silence, on the computer only
    const shadeFrom = `(uint32_t)${hex(N64_KIT.SQUARE)} << 16`, soundFrom = 'void game_sound(float *left, float *right, int count) {}';
    check(mainCode.includes(shadeFrom) && mainCode.includes(soundFrom), 'the Nintendo 64 program has the lines the test writes another way');
    const other = join(work, 'n64-kit-other.c');
    writeFileSync(other, mainCode.replace(shadeFrom, `(uint32_t)${hex(N64_KIT.SQUARE + 0x40)} << 16`).replace(soundFrom, 'void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++) left[i] = right[i] = 0.25f; }'));
    const found = await bothWays({ what: 'the Nintendo 64 program written another way on the computer, from its module', name: 'n64-kit-other', source, forComputer: other, kit: N64, machine, cartridge, words: 'proof', held: still, module: true, differs: true });
    check(found.wrongFrame === 0 && found.wrongSound === 0, `the Nintendo 64 program written another way: found at once in the picture (frame ${found.wrongFrame}) and in the sound (frame ${found.wrongSound})`);
  }

  // The PlayStation 2's kit, built for the computer from each game's module, as a game on the PlayStation 2 is
  // (lib/c.mjs, FROM_MODULE): the 3D, VU1 and textured programs of test:ps2-kit, the layout, events and screens
  // programs of test:ps2-gs, the EE and vector unit program of test:ps2-ee-vu, the IOP sound, pad and SIF program of
  // test:ps2-sound with every button and left stick direction, the timed IOP program of test:ps2-iop-time, the disc
  // drive program of test:ps2-disc, and the memory card program of test:ps2-cards. Every frame's picture, sound sample,
  // draw list, sound list and memory card file has to match WebAssembly's, and mismatches written on the computer only
  // have to be found
  console.log('\nThe PlayStation 2\'s kit, from its module, on a computer and as WebAssembly');
  {
    const PS2 = cKit('ps2'), machine = CONSOLES.ps2;
    const here = path => fileURLToPath(new URL(path, import.meta.url));
    const hex = value => `0x${(value >>> 0).toString(16).toUpperCase()}`;
    const bitsOf = float => new Uint32Array(new Float32Array([float]).buffer)[0];
    const table = rows => `{ ${rows.map(row => `{ ${row.map(hex).join(', ')} }`).join(', ')} }`;
    const pairTable = list => `{ ${list.map(([r, v]) => `{ ${hex(r)}, ${hex(v)} }`).join(', ')} }`;
    const written = (name, text) => {
      const source = join(work, `${name}.c`);
      writeFileSync(source, text);
      return source;
    };

    const ps2Template = readFileSync(here('../made-up-ps2.c'), 'utf8');
    const ps2Source = (program, { plainSums = false } = {}) => {
      const numbers = {
        PROGRAM: program, SHOWN_FORMAT: program === 'TEXTURED' ? '0xA' : '0',
        UPLOAD: `{ ${PS2_UPLOAD.map(hex).join(', ')} }`, FRAME_PACKET: `{ ${PS2_FRAME_PACKET.map(hex).join(', ')} }`,
        MOVING_AT: PS2_MOVING_AT, MOVING_Y: PS2_MOVING_Y, PLAIN_SUMS: plainSums ? 1 : 0, RADIUS: PS2_RADIUS,
        COS_BITS: hex(bitsOf(PS2_COS)), SIN_BITS: hex(bitsOf(PS2_SIN)), MIDDLE_X: PS2_MIDDLE[0], MIDDLE_Y: PS2_MIDDLE[1],
        CORNER_COUNT: PS2_CORNERS.length, PLACES: `{ ${PS2_CORNERS.map(([x, y]) => `{ ${x}, ${y}, ${PS2_CORNER_DEPTH}, 1 }`).join(', ')} }`,
        COLOURS: table(PS2_CORNERS.map(([, , ...colour]) => [...colour, 0x80])), DEPTH_ACROSS: `${PS2_DEPTH_ACROSS}f`,
        VU1_TAG: `{ ${PS2_VU1_TAG.map(hex).join(', ')} }`, STILL: table(PS2_STILL), TURNING: table(PS2_TURNING),
        BACKGROUND_3D: hex(PS2_BACKGROUND_3D), BACKGROUND: hex(PS2_BACKGROUND), SQUARE: hex(PS2_SQUARE),
        SQUARE_Y: PS2_SQUARE_Y, SQUARE_SIZE: PS2_SQUARE_SIZE, STEP: PS2_STEP,
      };
      return ps2Template.replace(/@([A-Z_0-9]+)@/g, (_, key) => numbers[key]);
    };
    const blank = Buffer.from('PS2');
    const solidSrc = written('ps2-3d', ps2Source('IN_3D'));
    for (const [what, name, source, count] of [
      ['two shaded triangles in 3D, one turning by the EE\'s floats', 'ps2-3d', solidSrc, 150],
      ['a square turned on vector unit 1 and kicked as a PACKED packet', 'ps2-vu1', written('ps2-vu1', ps2Source('ON_VU1')), 60],
      ['textured sprites with 4-bit and 8-bit palettes into a 16-bit framebuffer', 'ps2-textured', written('ps2-textured', ps2Source('TEXTURED')), 60],
    ]) {
      const held = Array.from({ length: count }, () => 0);
      const played = await bothWays({ what: `${what}, from its module`, name, source, kit: PS2, machine, cartridge: blank, words: 'proof', held, module: true, lists: true });
      check(pictures(played.frames) > 1, `${what}: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
    }
    const solidPlain = written('ps2-3d-plain', ps2Source('IN_3D', { plainSums: true }));
    const plainDiff = await bothWays({ what: 'the 3D program with a computer\'s float rounding on the computer, from its module', name: 'ps2-3d-plain', source: solidSrc, forComputer: solidPlain, kit: PS2, machine, cartridge: blank, words: 'proof', held: Array.from({ length: 150 }, () => 0), module: true, lists: true, differs: 'draw' });
    check(plainDiff.wrongFrame === 119 && plainDiff.wrongDrawList === 119, `the 3D program with a computer's rounding: found at frame ${plainDiff.wrongFrame} in the picture and frame ${plainDiff.wrongDrawList} in the draw list`);

    const gsTemplate = readFileSync(here('../made-up-ps2-gs.c'), 'utf8');
    const gsRow = step => {
      if (step.gif !== undefined) return [0, step.gif, step.qwords];
      if (step.read !== undefined) return [1, step.read, step.qwords];
      if (step.screen !== undefined) return [2, hex(step.screen), hex(step.value)];
      if (step.peek !== undefined) return [3, hex(step.peek), step.at];
      if (step.wait !== undefined) return [step.clear ? 5 : 4, hex(step.wait), hex(step.mask)];
      return [6, step.handler, step.counter];
    };
    const gsSource = (name, made) => {
      let first = 0;
      const numbers = {
        MEMORY: `{ ${made.blob.map(hex).join(', ')} }`, SHOWN: hex(made.shownFormat),
        START: table(made.start.map(gsRow)), STEPS: table(made.frames.flat().map(gsRow)),
        TURNS: table(made.frames.map(steps => [first, (first += steps.length, steps.length)])),
      };
      return written(name, gsTemplate.replace(/@([A-Z_0-9]+)@/g, (_, key) => numbers[key]));
    };
    for (const [what, name, made, count] of [
      ['the GS memory layout, formats, palettes and picture readback', 'ps2-gs-layout32', madeUpPs2Layout(32), 30],
      ['SIGNAL, FINISH, LABEL and the GS interrupt', 'ps2-gs-events', madeUpPs2Events(), 30],
      ['both read circuits, PMODE merging, DISPLAY and interlace', 'ps2-gs-screens', madeUpPs2Screens(), PS2_SCREENS.length * 2],
    ]) {
      const held = Array.from({ length: count }, () => 0);
      const played = await bothWays({ what: `${what}, from its module`, name, source: gsSource(name, made), kit: PS2, machine, cartridge: blank, words: 'proof', held, module: true, lists: true });
      if (name === 'ps2-gs-layout32') check(played.frames.subarray(8, 8 + 640 * 448 * 4).some(b => b !== 0 && b !== 0xFF), `${what}: draws its layout into the framebuffer`);
      else check(pictures(played.frames) > 1, `${what}: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
    }

    const eeVu = madeUpPs2EeVu();
    const eeVuBlocks = eeVu.memory.map(([at, words], i) => `static const uint32_t block${i}[] = { ${words.map(w => `0x${w.toString(16)}u`).join(', ')} };`);
    const eeVuTable = `static const struct { uint32_t at, count; const uint32_t *words; } blocks[] = { ${eeVu.memory.map(([at, words], i) => `{ ${at}u, ${words.length}, block${i} }`).join(', ')} };`;
    const eeVuCode = readFileSync(here('../made-up-ps2-ee-vu.c'), 'utf8')
      .replace(/@([A-Z_]+)@/g, (_, key) => String({ ...eeVu.names, BLOCKS: [...eeVuBlocks, eeVuTable].join('\n'), STEPS: eeVu.steps.map(l => `  ${l}`).join('\n') }[key]));
    const eeVuPlayed = await bothWays({ what: 'the EE FPU, MMI, DMAC, VIFs, vector units and all three GIF paths, from its module', name: 'ps2-ee-vu', source: written('ps2-ee-vu', eeVuCode), kit: PS2, machine, cartridge: blank, words: 'proof', held: Array.from({ length: 30 }, () => 0), module: true, lists: true });
    check(eeVuPlayed.drawLists.size > 1, `the EE and vector units: ${eeVuPlayed.drawLists.size} draw lists of their own`);

    const soundMade = ps2Sound.madeUpPs2Sound(), modData = ps2Sound.moduleData(), { R } = ps2Sound;
    const soundNumbers = {
      CORE1: hex(ps2Sound.CORE1), REVERB: pairTable(ps2Sound.REVERB), VOICES: pairTable(ps2Sound.VOICES),
      IRX_IN_IOP: hex(ps2Sound.IRX_IN_IOP), IRX_BODY: hex(ps2Sound.IRX_BODY), TONE_IN_MODULE: hex(modData.tone), CLICK_IN_MODULE: hex(modData.click),
      TONE_SIZE: ps2Sound.TONE.length, CLICK_SIZE: ps2Sound.CLICK.length, LOAD_AT: hex(PS2_LOAD_AT),
      REPLY: hex(soundMade.places.reply), RECEIVED: hex(soundMade.places.received), SIF_REND: hex(ps2Sound.SIF_REND),
      SERVER: hex(ps2Sound.SERVER), RPC_BUFFER_IN_MODULE: hex(modData.rpcBuffer), SERVER_ARGUMENTS: hex(soundMade.places.serverArguments),
      ANSWERED: hex(soundMade.places.answered), SERVER_BIND_TRANSFERS: hex(soundMade.places.serverBindTransfers),
      SERVER_CALL_TRANSFERS: hex(soundMade.places.serverCallTransfers), INIT_TRANSFERS: hex(soundMade.places.initTransfers),
      IRX_TRANSFERS: hex(soundMade.places.irxTransfers), BIND_TRANSFERS: hex(soundMade.places.bindTransfers),
      CALL_TRANSFERS: hex(soundMade.places.callTransfers), PAD_READ: `{ ${ps2Sound.PAD_READ.map(hex).join(', ')} }`,
      PAD_ANSWER: ps2Sound.PAD_ANSWER, PAD_ASKED: ps2Sound.PAD_ANSWER,
      PAD_SET_UP: ps2Sound.PAD_SET_UP.map(([bytes, answered]) => `  { static const uint8_t command[] = { ${bytes.map(hex).join(', ')} }; sio2(command, sizeof command, ${answered}); }`).join('\n'),
      LABEL_ENUM: ps2Sound.LABEL_NAMES.map(name => name.toUpperCase().replace(/[^A-Z0-9]+/g, '_')).join(', '),
      ATTR: hex(R.ATTR), TSA_HI: hex(R.TSA_HI), TSA_LO: hex(R.TSA_LO), STD: hex(R.STD), IRQA_HI: hex(R.IRQA_HI), IRQA_LO: hex(R.IRQA_LO),
      KON_HI: hex(R.KON_HI), KOFF_HI: hex(R.KOFF_HI), NOTE: hex(R.NOTE), ENDX_HI: hex(R.ENDX_HI), IRQINFO: hex(R.IRQINFO),
      VOICE0_VOLR: hex(ps2Sound.voice(0, R.VOLR)), VOICE0_PITCH: hex(ps2Sound.voice(0, R.PITCH)), VOICE1_VOLL: hex(ps2Sound.voice(1, R.VOLL)),
      ATTR_SET_UP: hex(ps2Sound.ATTR_SET_UP), ATTR_PLAYING: hex(ps2Sound.ATTR_PLAYING), TONE_AT: hex(ps2Sound.TONE_AT),
      CLICK_AT: hex(ps2Sound.CLICK_AT), IRQ_AT: hex(ps2Sound.IRQ_AT), MVOLR: hex(R.MVOLR),
      MASTER_SWEEP_AT: ps2Sound.MASTER_SWEEP_AT, MASTER_BACK_AT: ps2Sound.MASTER_BACK_AT, MASTER_SWEEP: hex(ps2Sound.MASTER_SWEEP),
      MASTER_RIGHT: hex(ps2Sound.MASTER_RIGHT), SWEEP_UP: hex(ps2Sound.SWEEP_UP), SWEEP_DOWN: hex(ps2Sound.SWEEP_DOWN),
      SWEEP_AT: ps2Sound.SWEEP_AT, PITCH_START: hex(ps2Sound.PITCH_START), PITCH_STEP: hex(ps2Sound.PITCH_STEP),
      PITCH_END: hex(ps2Sound.PITCH_END), TONE_EVERY: ps2Sound.TONE_EVERY, TONE_OFF: ps2Sound.TONE_OFF, CLICK_EVERY: ps2Sound.CLICK_EVERY,
      BACKGROUND: hex(PS2_BACKGROUND), SQUARE: hex(PS2_SQUARE), SQUARE_Y: PS2_SQUARE_Y, SQUARE_SIZE: PS2_SQUARE_SIZE,
    };
    const soundCode = readFileSync(here('../made-up-ps2-sound.c'), 'utf8').replace(/@([A-Z_0-9]+)@/g, (_, key) => soundNumbers[key]);
    const soundSource = written('ps2-sound', soundCode);
    const ps2Pressed = heldOf({ held: [[0, []], [30, ['CROSS']], [45, ['UP', 'L1']], [60, ['STICK_LEFT']], [75, ['STICK_DOWN', 'R2', 'START']], [90, ['STICK_RIGHT', 'STICK_UP', 'TRIANGLE']], [105, ['CIRCLE', 'SQUARE', 'DOWN', 'LEFT']], [120, ['RIGHT', 'R1', 'L2', 'SELECT']], [135, ['L3', 'R3']], [150, ['STICK_LEFT', 'STICK_RIGHT']], [165, []], [200, ['CROSS', 'CIRCLE']], [230, []]] }, machine, 240);
    const soundPlayed = await bothWays({ what: 'the IOP sound chip, SIF, RPC and SIO2 pad with every button and stick direction, from its module', name: 'ps2-sound', source: soundSource, kit: PS2, machine, cartridge: soundMade.elf, words: 'proof', held: ps2Pressed, module: true, lists: true });
    check(soundPlayed.loudest > 50, `the IOP sound chip: heard, as loud as ${soundPlayed.loudest} of the proof tools' steps`);
    check(soundPlayed.soundLists.size > 1, `the IOP sound chip: ${soundPlayed.soundLists.size} sound lists of its own`);
    const soundBroken = soundCode.replace(/W\(([^,]+), (0x[0-9A-F]+ \+ \(frame \* [^;]+)\);/, 'W($1, $2 + (frame == 20));').replace(`${hex(PS2_SQUARE)} | ONE << 32`, `${hex(PS2_SQUARE + 8)} | ONE << 32`);
    check(soundBroken !== soundCode && !soundBroken.includes(`${hex(PS2_SQUARE)} | ONE << 32`), 'the PS2 sound program has the lines the test writes another way');
    const soundDiff = await bothWays({ what: 'the PS2 sound program written another way on the computer, from its module', name: 'ps2-sound-other', source: soundSource, forComputer: written('ps2-sound-other', soundBroken), kit: PS2, machine, cartridge: soundMade.elf, words: 'proof', held: ps2Pressed.slice(0, 60), module: true, lists: true, differs: true });
    check(soundDiff.wrongFrame === 0 && soundDiff.wrongSoundList === 20 && soundDiff.wrongSound >= 20, `the PS2 sound program written another way: found at frame ${soundDiff.wrongFrame} in the picture, frame ${soundDiff.wrongSoundList} in the sound list and frame ${soundDiff.wrongSound} in the samples`);

    const timedMade = ps2Sound.madeUpPs2Sound({ timed: true });
    const timedNumbers = {
      SHORT_WAIT: ps2Sound.SHORT_WAIT, LONG_WAIT: ps2Sound.LONG_WAIT, TIMED_EVERY: ps2Sound.TIMED_EVERY, TIMED_AT: ps2Sound.TIMED_AT,
      LONG_WAIT_TAKEN: 'LONG_WAIT', MARK_0: hex(ps2Sound.TIMED_MARKS[0]), MARK_1: hex(ps2Sound.TIMED_MARKS[1]), MARK_2: hex(ps2Sound.TIMED_MARKS[2]),
      NOTE: hex(R.NOTE), KEEP_TIME: '  iop_keep_time();', LOAD_AT: hex(PS2_LOAD_AT), REPLY: hex(timedMade.places.reply),
      RECEIVED: hex(timedMade.places.received), SIF_REND: hex(ps2Sound.SIF_REND), INIT_TRANSFERS: hex(timedMade.places.initTransfers),
      IRX_TRANSFERS: hex(timedMade.places.irxTransfers), BIND_TRANSFERS: hex(timedMade.places.bindTransfers), CALL_TRANSFERS: hex(timedMade.places.callTransfers),
      LABEL_ENUM: ps2Sound.LABEL_NAMES.map(name => name.toUpperCase().replace(/[^A-Z0-9]+/g, '_')).join(', '),
      BACKGROUND: hex(PS2_BACKGROUND), SQUARE: hex(PS2_SQUARE), SQUARE_Y: PS2_SQUARE_Y, SQUARE_SIZE: PS2_SQUARE_SIZE,
    };
    const timedCode = readFileSync(here('../made-up-ps2-iop-time.c'), 'utf8').replace(/@([A-Z_0-9]+)@/g, (_, key) => timedNumbers[key]);
    const timedPlayed = await bothWays({ what: 'the IOP\'s own time on threads beside the EE (iop_keep_time), from its module', name: 'ps2-iop-time', source: written('ps2-iop-time', timedCode), kit: PS2, machine, cartridge: timedMade.elf, words: 'proof', held: Array.from({ length: 120 }, () => 0), module: true, lists: true });
    check(timedPlayed.soundLists.size > 1, `the IOP's own time: ${timedPlayed.soundLists.size} sound lists of its own`);

    const rpcTemplate = readFileSync(here('../made-up-ps2-rpc.c'), 'utf8');
    const rpcSource = (name, made) => {
      const numbers = {
        ...made.forC, LOAD_AT: hex(PS2_LOAD_AT), ELF_AT: made.sectors['MADE_UP.ELF'].at, ELF_SECTORS: made.sectors['MADE_UP.ELF'].count,
        BACKGROUND: hex(PS2_BACKGROUND), SQUARE: hex(PS2_SQUARE), SQUARE_Y: PS2_SQUARE_Y, SQUARE_SIZE: PS2_SQUARE_SIZE,
      };
      return written(name, rpcTemplate.replace(/@([A-Z_0-9]+)@/g, (_, key) => numbers[key]));
    };
    const discMade = madeUpPs2Reads(), discPath = join(work, 'ps2-disc.iso');
    writeFileSync(discPath, discMade.disc);
    const discPlayed = await bothWays({ what: 'the PS2 disc drive RPC servers reading an ISO, from its module', name: 'ps2-disc', source: rpcSource('ps2-disc', discMade), kit: PS2, machine, words: 'proof', held: Array.from({ length: 60 }, () => 0), disc: discPath, module: true, lists: true });
    check(discPlayed.served > 0 && discPlayed.again > 0 && discPlayed.went === discPlayed.again && discPlayed.drawLists.size > 1, `the PS2 disc drive: asked for ${discPlayed.served} sectors, paused ${discPlayed.again} times as WebAssembly and ${discPlayed.went} times on the computer, ${discPlayed.drawLists.size} draw lists`);

    const cardsMade = madeUpPs2Cards(), cardsPath = join(work, 'ps2-cards.iso');
    writeFileSync(cardsPath, cardsMade.disc);
    const cardsPlayed = await bothWays({ what: 'the PS2 memory cards RPC server, from its module', name: 'ps2-cards', source: rpcSource('ps2-cards', cardsMade), kit: PS2, machine, words: 'proof', held: Array.from({ length: 75 }, () => 0), disc: cardsPath, module: true, lists: true, cards: true });
    check(cardsPlayed.served > 0 && cardsPlayed.again > 0 && cardsPlayed.went === cardsPlayed.again && cardsPlayed.drawLists.size > 1, `the PS2 memory cards: asked for ${cardsPlayed.served} sectors, paused ${cardsPlayed.again} times as WebAssembly and ${cardsPlayed.went} times on the computer, ${cardsPlayed.drawLists.size} draw lists`);
  }

  // The GameCube's kit, built for the computer from each game's module, as a game on the GameCube is (lib/c.mjs,
  // FROM_MODULE): the program test:gamecube-kit proves against Dolphin, booted from its disc (GCM) with every button,
  // both sticks and both triggers held in turn and as a standalone program (DOL), plus the starting point. Every frame's
  // picture and every sample of sound has to be the same, and a field colour and sound change on the computer found
  console.log('\nThe GameCube\'s kit, from its module, on a computer and as WebAssembly');
  {
    const GC = cKit('gamecube'), machine = CONSOLES.gamecube, FRAMES = 300;
    const hex = value => `0x${(value >>> 0).toString(16).toUpperCase()}`;
    const made = gcProgram.madeUpGameCube(), tone = gcProgram.tone();
    const numbers = { ...gcProgram, TONE: made.tone, TONE_BLOCKS: tone.length / 32 };
    const gcTemplate = readFileSync(fileURLToPath(new URL('../gamecube-kit/main.c', import.meta.url)), 'utf8')
      .replace('@VIDEO@', gcProgram.VIDEO.map(([at, value]) => `{ ${hex(at)}, ${hex(value)} }`).join(', '))
      .replace('@TONE_BYTES@', [...tone].map(byte => hex(byte)).join(', '))
      .replace(/@([A-Z_]+)@/g, (_, key) => `${hex(numbers[key])}u`);
    const gcSource = join(work, 'gc-kit.c'), gcOtherSource = join(work, 'gc-kit-other.c'), startGc = join(work, 'start-gc.c');
    writeFileSync(gcSource, gcTemplate);
    writeFileSync(startGc, startingFiles('test-gamecube', { console: 'gamecube', name: 'Test GameCube (World)', title: 'TEST', code: '', sha1: '' }, { language: 'c' })['src/main.c']);
    const PRESSES = [
      [30, ['A']], [36, ['B']], [42, ['X']], [48, ['Y']], [54, ['Z']], [60, ['START']], [66, ['UP']], [72, ['DOWN']], [78, ['LEFT']],
      [84, ['RIGHT']], [90, ['L']], [96, ['R']], [102, ['L_ANALOG']], [108, ['R_ANALOG']], [114, ['STICK_LEFT']], [120, ['STICK_RIGHT']],
      [126, ['STICK_UP']], [132, ['STICK_DOWN']], [138, ['STICK_LEFT', 'STICK_UP']], [144, ['STICK_RIGHT', 'STICK_DOWN']], [150, ['C_LEFT']],
      [156, ['C_RIGHT']], [162, ['C_UP']], [168, ['C_DOWN']], [174, ['C_RIGHT', 'C_UP']], [180, ['A', 'B', 'X', 'Y', 'Z']], [186, []],
    ];
    const buttons = heldOf({ held: [[0, []], ...PRESSES] }, machine, FRAMES);
    const gcDiscPath = join(work, 'made-up-gc.iso');
    writeFileSync(gcDiscPath, gcProgram.madeUpGameCubeDisc({ program: made }).image);
    const played = await bothWays({ what: 'the GameCube program on its disc, every button, stick and trigger, from its module', name: 'gc-kit', source: gcSource, kit: GC, machine, words: 'proof', held: buttons, disc: gcDiscPath, module: true });
    check(pictures(played.frames) > 50, `the GameCube program on its disc: its picture changes as it plays, ${pictures(played.frames)} pictures of its own`);
    check(played.loudest > 50, `the GameCube program on its disc: heard, as loud as ${played.loudest} of the proof tools' steps`);
    const dolPlayed = await bothWays({ what: 'the GameCube program given alone (DOL), from its module', name: 'gc-kit-dol', source: gcSource, kit: GC, machine, cartridge: made.dol, words: 'proof', held: buttons.slice(0, 60), module: true });
    check(!dolPlayed.frames.subarray(0, 8 + 640 * 240 * 4).equals(played.frames.subarray(0, 8 + 640 * 240 * 4)), 'the GameCube program: a disc shows the bottom field first, and a program alone the top field');
    const started = await bothWays({ what: 'the GameCube starting point, from its module', name: 'start-gc', source: startGc, kit: GC, machine, cartridge: made.dol, words: 'proof', held: buttons.slice(0, 60), module: true });
    check(pictures(started.frames) === 2, `the GameCube starting point: blue, and green while a button is held, ${pictures(started.frames)} pictures`);
    const changes = [
      ['square(x, SQUARE, SQUARE_ODD);', 'square(x, SQUARE_ODD, SQUARE);'],
      ['for (unsigned i = 0; i < sizeof tone; i++) gc_write8(TONE + i, tone[i]);', 'for (unsigned i = 0; i < sizeof tone; i++) gc_write8(TONE + i, i % 4 < 2 ? 0 : tone[i]);'],
    ];
    check(changes.every(([from]) => gcTemplate.includes(from)), 'the GameCube program has the lines the test writes another way');
    writeFileSync(gcOtherSource, changes.reduce((code, [from, to]) => code.replace(from, to), gcTemplate));
    const found = await bothWays({ what: 'the GameCube program written another way on the computer, from its module', name: 'gc-kit-other', source: gcSource, forComputer: gcOtherSource, kit: GC, machine, words: 'proof', held: buttons.slice(0, 60), disc: gcDiscPath, module: true, differs: true });
    check(found.wrongFrame === 0 && found.wrongSound >= 0 && found.wrongSound <= 2, `the GameCube program written another way: found at frame ${found.wrongFrame} in the picture and frame ${found.wrongSound} in the sound`);
  }

  // Launcher game shared libraries: direct C and wasm2c modules behind launcher/module.h, ABI version check,
  // copy/extra metadata reporting, byte-exact frame/sample comparison with WebAssembly, and mismatch detection
  console.log('\nLauncher game modules (shared libraries, direct C and wasm2c)');
  {
    const loader = ensureLoader();
    const MADE_UP = cKit('made-up'), machine = CONSOLES['made-up'];
    const compiler = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const shared = sharedLibFlags();
    const badSrc = join(work, 'launcher-bad-abi.c'), badLib = join(work, `launcher-bad-abi${sharedLibExt()}`);
    writeFileSync(badSrc, '#include "module.h"\nDP_MODULE_API int dp_module_describe(uint32_t host, uint32_t *mod, const dp_module_api **api) { if (mod) *mod = 999u; if (api) *api = NULL; (void)host; return 0; }\n');
    execFileSync(compiler, ['-std=c11', '-O2', '-Wall', '-Wextra', '-DDP_MODULE_BUILDING', '-I', LAUNCHER_DIR, ...shared, '-o', badLib, badSrc], { encoding: 'utf8' });
    const refused = spawnSync(loader, ['--allow-unsigned', '--refuse', badLib], { encoding: 'utf8' });
    check(refused.status === 0 && refused.stdout.includes('version 2, module reported version 999'), `launcher ABI version mismatch: ${refused.stdout.trim()}`);

    const game = fileURLToPath(new URL('../made-up-game.c', import.meta.url));
    const cartridge = Buffer.concat([Buffer.from('MADEUP'), Buffer.from(new Uint16Array([0x001F, 0x07E0, 0xF800, 0xFFFF, 0x0000, 0, 0, 0]).buffer)]);
    const r = random(SEED + 29), words = 'proof&later=37';
    const held = Array.from({ length: 200 }, () => (r.chance(0.5) ? 0 : 1 << r.int(machine.buttons.length)));
    const cartSha1 = createHash('sha1').update(cartridge).digest('hex');
    const meta = {
      gameId: 'made-up',
      title: 'Made-up Test Module',
      consoleId: 'made-up',
      consoleName: machine.name,
      screenWidth: machine.screen[0],
      screenHeight: machine.screen[1],
      frameTicks: machine.frame[0],
      frameClock: machine.frame[1],
      soundRate: machine.sound,
      hasTouch: false,
      usesDisc: false,
      buttons: machine.buttons,
      copies: [
        { id: 'main', label: 'Made-up cartridge', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: machine.largest, versions: [{ name: 'Made Up (World)', sha1: cartSha1, title: 'MADEUP', code: 'MU', sizeBytes: cartridge.length }] },
        { id: 'addon', label: 'Add-on cartridge', kind: 'cartridge', required: false, extensions: '.mu', maxBytes: machine.largest, versions: [] },
      ],
      extras: [
        { id: 'widescreen', name: 'Widescreen', description: 'Wider view.', needsCopy: null, defaultOn: false },
        { id: 'boost', name: 'Boost Mode', description: 'Needs add-on.', needsCopy: 'addon', defaultOn: false },
      ],
      hasExtraSet: false,
    };

    await bothWays({ what: 'made-up shared library, built directly', name: 'shared-direct', source: game, kit: MADE_UP, machine, cartridge, words, held, sharedModule: true, meta });
    await bothWays({ what: 'made-up shared library, from its module (wasm2c)', name: 'shared-module', source: game, kit: MADE_UP, machine, cartridge, words, held, module: true, sharedModule: true, meta });

    const bonusFile = join(work, 'shared-addon.mu');
    writeFileSync(bonusFile, Buffer.from([1, 2, 3, 4]));
    for (const [label, lib] of [['direct', join(work, `shared-direct${sharedLibExt()}`)], ['wasm2c', join(work, `shared-module${sharedLibExt()}`)]]) {
      const inspected = execFileSync(loader, ['--allow-unsigned', '--inspect', lib, '--toggle', 'boost=1', '--attach', `addon=${bonusFile}`, '--toggle', 'boost=1'], { encoding: 'utf8' });
      const ok = inspected.includes(`build_way=${label === 'wasm2c' ? 'module' : 'direct'}`) &&
        inspected.includes(`copy=main:1:0:1:${cartSha1}`) &&
        inspected.includes('toggle=boost:0:0:0:') &&
        inspected.includes('attach=addon:1:1:') &&
        inspected.includes('toggle=boost:1:1:1:');
      check(ok, `made-up ${label} shared library reports copy metadata and optional-copy extras gating`);
    }

    const gameCode = readFileSync(game, 'utf8'), brokenSrc = join(work, 'shared-broken.c');
    check(gameCode.includes('pixels[y * width + frame % width] = bar;') && gameCode.includes('left[i] = right[i] = pressed < 0 ? 0 :'), 'made-up game has the lines altered on the shared library');
    const brokenCode = gameCode.replace('pixels[y * width + frame % width] = bar;', 'pixels[y * width + frame % width] = bar ^ 1u;').replace('left[i] = right[i] = pressed < 0 ? 0 :', 'left[i] = right[i] = pressed < 0 ? 0.125f :');
    writeFileSync(brokenSrc, brokenCode);
    await bothWays({ what: 'made-up shared library with altered frame and sample', name: 'shared-broken', source: game, forComputer: brokenSrc, kit: MADE_UP, machine, cartridge, words, held: held.slice(0, 60), differs: true, sharedModule: true, meta });

    const sdl = sdl3Flags();
    if (sdl) {
      const sdlLauncher = buildLauncher(exe('dreamports-launcher'));
      await bothWays({ what: `SDL3 launcher (${sdl.version}), made-up shared library built directly`, name: 'sdl3-direct', source: game, kit: MADE_UP, machine, cartridge, words, held, sharedModule: true, launcherBin: sdlLauncher, meta });
      await bothWays({ what: `SDL3 launcher (${sdl.version}), made-up shared library from its module (wasm2c)`, name: 'sdl3-module', source: game, kit: MADE_UP, machine, cartridge, words, held, module: true, sharedModule: true, launcherBin: sdlLauncher, meta });
    } else {
      console.log('  skip: SDL3 launcher checks (libsdl3-dev is not installed on this runner)');
    }
  }
}

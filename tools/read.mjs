// npm run dp -- read <game> <function> [--arm | --thumb] [--bytes <n>] [--frame <n>]: prints one of the original's
// functions, its ARM or Thumb instructions, from the contributor's own copy, for a function its decompilation has no
// C for, so it can be rewritten as readable JavaScript from how the original does it. <function> is an address, such
// as 0x08016078, a name in the game's code map, such as FUN_08016078, or a label of the release the game's labels
// come from, such as sub_8029ED8, as portmap reads them. It reads the whole function the address is in, as the code
// map has it. mGBA's own decoder reads each instruction (gba/read.c), so each line is what mGBA's debugger shows for
// it, and this adds the code map's names of the functions it calls or loads. --arm and --thumb say which
// instructions it is when the tools guess wrong, --bytes reads that many bytes from the address instead, and --frame
// reads code the game copies into the console's memory as it is that many frames after power-on. What it prints
// comes from the copy, so it goes only to the terminal, and to .dreamports/read/, which the ignore rules keep out of
// commits. A coding agent that reads it sends it to the company that runs the agent's model, as it does anything it
// reads. After it come any notes people left on that function (docs/NOTES.md).
//
// On an NES game it prints the function's 6502 instructions, which the tools' own decoder reads (nes/6502.mjs,
// nes/read.mjs): <function> is a bank and an address, such as 04:923F, a label as a game's code names it, such as
// sub_04_923F or sub_C39C, or an offset in the program as the code map numbers it, and --bytes is its only option.
//
// On a Super Nintendo game it prints the function's 65816 instructions, each at the length the processor's mode gives
// it, which the tools' own table reads (snes/65816.mjs, snes/read.mjs): <function> is a place in the ROM as the code map
// keys it, such as 00012345, an address, such as $80:8123, a name in the code map or a label, such as sub_808123, and
// --mode a8i8, a8i16, a16i8, a16i16 or e gives the mode it starts in where the code map doesn't say. With --spc it
// prints the program the game gave the sound processor instead, from an address in its memory, such as 0400, as that
// memory is --frame frames after power-on, 60 unless it says (snes/spc700.mjs).
//
// On a PlayStation game it prints the function's MIPS instructions, from the program the copy boots, which the tools'
// own decoder reads (ps1/mips.mjs, ps1/read.mjs): <function> is an address, such as 0x800C1234, a name in the code map
// or a label with an address, such as func_800C1234, and --bytes is its only option.
//
// On a Nintendo 64 game it prints the function's VR4300 instructions, from the code the cartridge starts, which the
// tools' own decoder reads (lib/mips.mjs, n64/read.mjs): <function> is an address, such as 0x80246000, a name in the code
// map or a label with an address, such as func_80246000, and --bytes is its only option but --rsp <address>, which
// reads the words as the RSP's instructions, a microcode, laid out from that address in the RSP's own 4 KB, 0x1080 for
// a game's microcode.
//
// On a PlayStation 2 game it prints any code its code map has, read off the disc by the tools' own decoders
// (ps2/read.mjs): the EE's MIPS, MMI and vector unit 0 instructions (ps2/ee.mjs), an IOP module's MIPS, or a vector
// unit's program as its pairs of instructions (ps2/vu.mjs). <function> is an address, such as 0x00123456, a code map
// key, such as 00000120@MCMAN.IRX or 00340010~vu, a name in the code map or a label with an address, and --bytes is its
// only option.

import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { LOCAL } from './lib/paths.mjs';
import { hex, readCodeMap, readOriginal } from './lib/proof-files.mjs';
import { copyWith, verifyCopySha1 } from './lib/copies.mjs';
import { readAnyCopy } from './lib/read-copy.mjs';
import { CONSOLES } from './consoles.mjs';
import { findFunctions, looksLikeArm } from './gba/functions.mjs';
import { MGBA_VERSION, READER } from './gba/build.mjs';
import { unpackedFor } from './gba/unpack.mjs';
import { ensureOriginal } from './gba/original.mjs';
import { readShifts } from './portmap.mjs';
import { NOTES_CAUTION, notesAbout, showAll } from './notes.mjs';
import { draftC } from './lib/draft-c.mjs';
import { versionTwins } from './lib/twins.mjs';
import { readNes } from './nes/read.mjs';
import { readPs1 } from './ps1/read.mjs';
import { readN64 } from './n64/read.mjs';
import { readPs2 } from './ps2/read.mjs';
import { readGamecube } from './gamecube/read.mjs';
import { readSnes } from './snes/read.mjs';

const USAGE = 'Usage: npm run dp -- read <game> <address or name>... [--draft] [--quiet] [--arm | --thumb] [--bytes <n>] [--frame <n>] [--mode <mode>] [--spc] [--rsp <address>]';
const CARTRIDGE = 0x08000000;
// the work RAMs, where games copy code to run it faster
const MEMORY = [[0x02000000, 0x02040000], [0x03000000, 0x03008000]];
// how much is read when the code map doesn't say how long the function is, and how many frames the game runs before
// code in its memory is read, unless --bytes and --frame say
const SOME_BYTES = 256, FRAMES = 60;
// a line of an instruction or of data, not the line that says the mode changes
const LINE = /^[0-9A-F]{8}:/;
// the consoles whose instructions read knows, and what reads each
const READERS = { gba: readGba, nes: readNes, snes: readSnes, ps1: readPs1, n64: readN64, ps2: readPs2, gamecube: readGamecube };
// the consoles whose reader reads the copy itself, the program a disc boots or a cartridge in the console's byte order,
// rather than the whole copy as it is
const OFF_DISC = new Set(['ps1', 'n64', 'ps2', 'gamecube']);
const KNOWN = Object.keys(READERS).map(id => `the ${CONSOLES[id].name}`).join(', ').replace(/, ([^,]+)$/, ' and $1');

export async function run(args) {
  const { rest, flags } = options(args);
  const [game, ...whats] = rest;
  if (!game || !whats.length) throw new Error(USAGE);
  const original = readOriginal(game);
  const reader = READERS[original.console];
  if (!reader) throw new Error(`read knows the instructions of ${KNOWN}, and no other console's yet: a disassembler on this computer reads ${original.console} code (docs/CONSOLES.md).`);
  if (flags.rsp !== undefined && original.console !== 'n64') throw new Error('--rsp reads a Nintendo 64 game\'s microcode, the RSP\'s instructions.');
  const codeMap = readCodeMap(game);
  if (!codeMap) throw new Error(`games/${game}/proof/ has no code map yet: npm run dp -- codemap ${game} makes one.`);
  const copy = copyWith(original.sha1);
  if (!copy) throw new Error(`read reads ${original.name}. Show the tools your copy first: npm run dp -- rom <file>.`);
  if (!(await verifyCopySha1(copy, original.sha1, path => readAnyCopy(path, original.console)))) throw new Error(`${copy.path} isn't ${original.name} any more: npm run dp -- rom checks it again.`);
  const bytes = OFF_DISC.has(original.console) ? null : readFileSync(copy.path);
  const folder = join(LOCAL, 'read', game);
  mkdirSync(folder, { recursive: true });
  const cache = {};
  let draftContext = null;
  if (flags.draft) {
    const knownAddresses = new Map();
    const knownTwins = new Map();
    const codeMapNames = new Map(codeMap.functions.filter(f => f.name).map(f => [f.address, f.name]));
    try {
      const vt = versionTwins(`${game}/c`);
      for (const [nm, addr] of vt.named) knownAddresses.set(addr, nm);
      for (const [nm, addrs] of vt.twins) if (addrs.size === 1) knownTwins.set([...addrs][0], nm);
    } catch {
      // draft still works using code map names when no C version exists yet
    }
    draftContext = { knownAddresses, knownTwins, codeMapNames };
  }
  for (let i = 0; i < whats.length; i++) {
    const { key, text, has } = await reader({ game, what: whats[i], original, codeMap, copy, bytes, flags, cache });
    writeFileSync(join(folder, `${key}.txt`), text);
    let draftNote = '';
    if (draftContext) {
      const mapped = codeMap.functions.find(f => f.key === key || f.address === parseInt(key, 16));
      const { code, missingAddresses } = draftC({
        console: original.console,
        key,
        name: mapped?.name,
        address: mapped?.address ?? (/^[0-9A-F]{8}$/i.test(key) ? parseInt(key, 16) : undefined),
        text,
        ...draftContext,
      });
      writeFileSync(join(folder, `${key}.c`), code);
      const missingCount = Object.keys(missingAddresses).length;
      draftNote = `  draft: .dreamports/read/${game}/${key}.c${missingCount ? ` (${missingCount} unmapped address${missingCount === 1 ? '' : 'es'})` : ''}`;
    }
    const notes = notesAbout(game, has);
    if (flags.quiet) {
      const summary = text.split('\n').find(line => line.trim() && !line.startsWith('Careful:')) ?? key;
      console.log(`.dreamports/read/${game}/${key}.txt  ${summary}${draftNote}${notes.length ? ` (${notes.length} note${notes.length === 1 ? '' : 's'})` : ''}`);
      if (notes.length) {
        console.log(`Notes on ${key}. ${NOTES_CAUTION}`);
        showAll(notes);
      }
    } else {
      if (i > 0) console.log('');
      console.log(text);
      if (whats.length === 1) {
        console.log(`Also kept in .dreamports/read/${game}/${key}.txt. It comes from your copy of the game: never put it in a commit, an issue or a pull request. A coding agent that reads it sends it to the company that runs the agent's model.`);
      } else {
        console.log(`Also kept in .dreamports/read/${game}/${key}.txt.`);
      }
      if (draftNote) console.log(`C draft kept in .dreamports/read/${game}/${key}.c.${draftNote.includes('unmapped') ? ` ${draftNote.match(/\([^)]+\)/)[0]}` : ''}`);
      if (notes.length) {
        console.log(`\nNotes on this function, from people who worked on it. ${NOTES_CAUTION}\n`);
        showAll(notes);
      }
    }
  }
  if (flags.quiet || whats.length > 1) {
    console.log('These come from your copy of the game: never put them in a commit, an issue or a pull request. A coding agent that reads them sends them to the company that runs the agent\'s model.');
  }
  return 0;
}

// caches GBA findFunctions results per ROM SHA-1 in .dreamports/read/ so repeated reads don't re-trace the cartridge (#2088)
function tracedGba(sha1, bytes) {
  const file = join(LOCAL, 'read', `gba-${sha1}-traced.json`);
  try {
    if (existsSync(file)) {
      const kept = JSON.parse(readFileSync(file, 'utf8'));
      if (kept?.v === 1 && Array.isArray(kept.functions)) {
        return kept.functions.map(([address, size, thumb]) => ({ address, size, thumb: Boolean(thumb) }));
      }
    }
  } catch {
    // rebuild below
  }
  const found = findFunctions(bytes);
  try {
    mkdirSync(join(LOCAL, 'read'), { recursive: true });
    writeFileSync(file, JSON.stringify({ v: 1, functions: found.map(f => [f.address, f.size, f.thumb ? 1 : 0]) }));
  } catch {
    // ignore cache write failure
  }
  return found;
}

// what read prints for a Game Boy Advance game: { key, text, has }, the name its file is kept by, the text, and whether
// something a note is about is in what it read
function readGba({ game, what, original, codeMap, copy, bytes, flags, cache = {} }) {
  const { address, label, kind } = resolve(game, codeMap, what);
  const inMemory = MEMORY.some(([from, to]) => address >= from && address < to);
  if (!inMemory && (address < CARTRIDGE || address >= CARTRIDGE + bytes.length)) {
    throw new Error(`0x${hex(address)} isn't in ${original.name}'s cartridge, or in the work RAM games copy code into.`);
  }
  const mapped = codeMap.functions.find(f => address >= f.address && address < f.address + f.size);
  // the function it's in, and the one the tools find there by following the game's code, which knows whether it's
  // ARM or Thumb
  const owner = mapped?.address ?? address;
  const found = inMemory ? [] : (cache.found ??= tracedGba(original.sha1, bytes));
  const traced = found.find(f => owner >= f.address && owner < f.address + f.size);

  let start = address, length, extent;
  if (flags.bytes) {
    length = flags.bytes;
    extent = `${length} bytes from there, as --bytes asks`;
  } else if (mapped) {
    [start, length] = [mapped.address, mapped.size];
    extent = `the whole function, ${length} bytes, as the code map has it`;
  } else if (traced) {
    [start, length] = [traced.address, traced.size];
    extent = `${length} bytes, as far as the tools can follow its code, since the code map doesn't list it`;
  } else {
    length = SOME_BYTES;
    extent = `its first ${length} bytes, since the code map doesn't list it: --bytes <n> reads more`;
  }
  // a program the cartridge keeps packed is read as the game unpacks it, whichever frame it does it at, unless --frame
  // asks for one
  const unpacked = flags.frame === undefined ? unpackedFor(() => bytes, codeMap, start, join(LOCAL, 'read')) : [];
  const frames = flags.frame ?? (inMemory && !unpacked.length ? FRAMES : 0);
  if (!cache.ensured) {
    ensureOriginal(console.log);
    cache.ensured = true;
  }
  const read = (mode, from, count, functions) => {
    const result = spawnSync(READER, [copy.path, String(frames), mode, hex(from), String(count), ...unpacked], { input: functions, encoding: 'utf8', maxBuffer: 256 << 20 });
    if (result.error || result.status !== 0) throw new Error(`mGBA's decoder didn't run: ${result.error?.message ?? result.stderr.trim()}`);
    return result.stdout.trimEnd().split('\n');
  };

  // ARM or Thumb: as --arm or --thumb says, or as the tools found the function by following the game's code, or else
  // as its first words look
  let arm = !!flags.arm, why = `as --${arm ? 'arm' : 'thumb'} asks`;
  if (!flags.arm && !flags.thumb) {
    if (traced?.address === owner) {
      arm = !traced.thumb;
      why = 'as the tools found them by following the game\'s code';
    } else {
      const words = owner % 4 ? [] : read('arm', owner, 16).filter(line => LINE.test(line)).map(line => parseInt(line.split(/\s+/)[1], 16));
      arm = looksLikeArm(words);
      why = 'from how the first ones look';
    }
    why += `: --${arm ? 'thumb' : 'arm'} reads them as ${arm ? 'Thumb' : 'ARM'}`;
  }

  const names = (cache.names ??= new Map(codeMap.functions.filter(f => f.name).map(f => [f.address, f.name])));
  // from the whole code map, so that what another entry's code loads shows as data, unless --arm or --thumb asks for
  // these bytes as one thing or the other
  const functions = inMemory || flags.arm || flags.thumb ? '' : (cache.functions ??= functionsFor(codeMap, bytes, found));
  const lines = read(arm ? 'arm' : 'thumb', start, length, functions).map(line => {
    // a branch's or a call's address, a value loaded from the pool, or a word of it
    const text = line.split('\t')[1] ?? '';
    const value = text.match(/^b\S* 0x([0-9A-F]{8})$/)?.[1] ?? text.match(/=0x([0-9A-F]{8})/)?.[1] ?? text.match(/^\.word 0x([0-9A-F]{8})$/)?.[1];
    const name = value && names.get(parseInt(value, 16) & ~1);
    return name ? `${line}  @ ${name}` : line;
  });

  const name = !mapped?.name ? `0x${hex(start)}` : mapped.address === start ? `${mapped.name}, at 0x${hex(start)}` : `0x${hex(start)}, inside ${mapped.name},`;
  const inDoubt = kind === 'label' && !codeMap.functions.some(f => f.address === address) && traced?.address !== address;
  const head = [
    ...(inDoubt ? [`Careful: ${what} isn't where a function starts in this copy, so this may be the wrong function. A label comes from another release of the game, and games/${game}/proof/names.json may not say how far this one moved it. Check it against the label's code, or name the function by its address.`] : []),
    `${name} in ${original.name}: ${extent}.`,
    ...(label ? [label] : []),
    ...(address !== start ? [`0x${hex(address)} is inside it.`] : []),
    `${arm ? 'ARM' : 'Thumb'} instructions, ${why}.`,
    ...(lines.some(line => line.startsWith('@ ')) ? ['The code changes between ARM and Thumb partway, and a line starting with @ says where.'] : []),
    ...(unpacked.length ? [`Read as the game unpacks it to 0x${unpacked[1]} from the cartridge, where it's packed: --frame <n> reads the console's memory as the game left it that many frames after power-on.`] : inMemory ? [`Read from the console's memory ${frames} frames after power-on, as the game left it then: --frame <n> reads it at another.`] : []),
    `Each line is an address, the bytes there and the instruction they make, as mGBA ${MGBA_VERSION}'s debugger shows it. tools/README.md, Reading the original's instructions, explains them.`,
  ];
  const has = about => {
    const at = addressOf(game, codeMap, about);
    return at >= start && at < start + length;
  };
  return { key: hex(start), text: [...head, '', ...lines, ''].join('\n'), has };
}

// the address something in a note's About: line means, or -1 when it isn't a function
function addressOf(game, codeMap, what) {
  try {
    return resolve(game, codeMap, what).address;
  } catch {
    return -1;
  }
}

function options(args) {
  const rest = [], flags = {};
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--arm' || arg === '--thumb' || arg === '--spc' || arg === '--quiet' || arg === '--draft') flags[arg.slice(2)] = true;
    else if (arg === '--mode') {
      flags.mode = args[++i];
      if (!flags.mode) throw new Error(`--mode needs a mode. ${USAGE}`);
    }
    else if (arg === '--bytes' || arg === '--frame') {
      const value = Number(args[++i]);
      if (!Number.isInteger(value) || value < (arg === '--bytes' ? 1 : 0)) throw new Error(`${arg} needs a whole number. ${USAGE}`);
      flags[arg.slice(2)] = value;
    } else if (arg === '--rsp') {
      if (args[i + 1] === undefined || args[i + 1].startsWith('--')) throw new Error(`--rsp needs where the first word runs in the RSP's instructions, such as 0x1080. ${USAGE}`);
      flags.rsp = args[++i];
    } else if (arg.startsWith('--')) throw new Error(`read has no ${arg}. ${USAGE}`);
    else rest.push(arg);
  }
  if (flags.arm && flags.thumb) throw new Error('--arm or --thumb, not both.');
  return { rest, flags };
}

/** The address a function is given by: an address, a name in the code map, or a label of the release the game's
 *  labels come from, moved by the game's proof/names.json as portmap moves it. */
export function resolve(game, codeMap, what) {
  const number = what.match(/^(?:0x)?([0-9a-f]{7,8})$/i);
  if (number) return { address: parseInt(number[1], 16) & ~1 };
  const named = codeMap.functions.find(f => f.name === what) ?? codeMap.functions.find(f => f.name?.toLowerCase() === what.toLowerCase());
  if (named) return { address: named.address };
  const label = what.match(/^[A-Za-z][A-Za-z0-9]*_0?(8[0-9a-f]{6})$/i);
  if (label) {
    const address = (parseInt(label[1], 16) | CARTRIDGE) & ~1;
    const by = readShifts(game).find(s => address >= s.from && address <= s.to)?.by ?? 0;
    return { address: address - by, kind: 'label', label: by ? `${what} is 0x${hex(address - by)} in this copy, ${by} bytes before its label, as games/${game}/proof/names.json says.` : null };
  }
  throw new Error(`"${what}" isn't an address, such as 0x08016078, a name in games/${game}/proof/code-map.json, or a label, such as sub_8016078.`);
}

/** The code map's functions as the reader takes them, a line each: its address, its size and 1 if it's ARM or else 0.
 *  Those the tools find by following the game's code they know the mode of, and the rest it goes by how they look. */
export function functionsFor(codeMap, bytes, found) {
  const traced = new Map(found.map(f => [f.address, f]));
  const end = CARTRIDGE + bytes.length;
  return codeMap.functions.filter(f => f.address >= CARTRIDGE && f.address < end).map(f => {
    const words = f.address % 4 || f.address + 16 > end ? [] : [0, 4, 8, 12].map(at => bytes.readUInt32LE(f.address - CARTRIDGE + at));
    const arm = traced.has(f.address) ? !traced.get(f.address).thumb : looksLikeArm(words);
    return `${hex(f.address)} ${f.size} ${arm ? 1 : 0}\n`;
  }).join('');
}

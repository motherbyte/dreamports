// npm run test:empty-bus: what the console's processor reads where the console has no memory, 0x4000 up to the work
// memory and 0x10000000 up, through the GBA kit's gba_load32, gba_load16 and gba_load8 (kit/gba/c/bus.c), measured
// against the reference emulator with a program of the project's own, so it needs nobody's copy of any game. The
// program is the console's own instructions, written here: a Thumb function in a made-up cartridge loads a word, an
// unaligned word, two halfwords, an odd halfword and two bytes from those addresses, and the start runs it there and
// from the fast work memory twice, copied to a word's start and to its second half, and then an ARM function loads a
// word, a halfword, a byte and an unaligned word, and then a word and a halfword from past the fast work memory's end
// and a byte from past the slow one's, which the console repeats. mGBA gives the code after each of the others, by its
// own rules for each, and the kit's functions, told each load's address and its instruction's, have to give the same.

import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { buildWasm } from '../lib/c.mjs';
import { ensureOriginal, runOriginal } from '../gba/original.mjs';
import { memorySpec } from '../lib/memory.mjs';
import { madeUpGame } from './made-up-game.mjs';

const WORK = join(LOCAL, 'tmp', 'empty-bus-test');
const CARTRIDGE = 0x08000000;
// the Thumb function, at 0x08000300 and copied to 0x03000400 and 0x03000482, which keeps what it reads where r0 says
const THUMB = 0x08000300, IN_WORK = [0x03000400, 0x03000482], THUMB_CODE = [
  0x2120, 0x0309, 0x3110, // mov r1, #0x20; lsl r1, r1, #12; add r1, #0x10: 0x00020010
  0x2201, 0x0612, //         mov r2, #1; lsl r2, r2, #24: 0x01000000
  0x2301, 0x071B, //         mov r3, #1; lsl r3, r3, #28: 0x10000000
  0x2503, //                 mov r5, #3
  0x680C, 0x6004, //         +0x10 ldr r4, [r1, #0]; str r4, [r0, #0]
  0x5954, 0x6044, //         +0x14 ldr r4, [r2, r5]; str r4, [r0, #4]
  0x884C, 0x6084, //         +0x18 ldrh r4, [r1, #2]; str r4, [r0, #8]
  0x881C, 0x60C4, //         +0x1C ldrh r4, [r3, #0]; str r4, [r0, #12]
  0x2605, //                 mov r6, #5
  0x5B8C, 0x6104, //         +0x22 ldrh r4, [r1, r6]; str r4, [r0, #16]
  0x78CC, 0x6144, //         +0x26 ldrb r4, [r1, #3]; str r4, [r0, #20]
  0x785C, 0x6184, //         +0x2A ldrb r4, [r3, #1]; str r4, [r0, #24]
  0x4770, //                 bx lr
];
// each load of the Thumb function: how far into it, how wide and where it reads
const THUMB_LOADS = [[0x10, 32, 0x00020010], [0x14, 32, 0x01000003], [0x18, 16, 0x00020012], [0x1C, 16, 0x10000000], [0x22, 16, 0x00020015], [0x26, 8, 0x00020013], [0x2A, 8, 0x10000001]];
// the ARM function, at 0x08000380
const ARM = 0x08000380, ARM_CODE = [
  0xE3A01802, 0xE3811010, // mov r1, #0x20000; orr r1, r1, #0x10
  0xE3A03201, //             mov r3, #0x10000000
  0xE5914000, 0xE5804000, // +0x0C ldr r4, [r1]; str r4, [r0, #0]
  0xE1D140B2, 0xE5804004, // +0x14 ldrh r4, [r1, #2]; str r4, [r0, #4]
  0xE5D34001, 0xE5804008, // +0x1C ldrb r4, [r3, #1]; str r4, [r0, #8]
  0xE5914003, 0xE580400C, // +0x24 ldr r4, [r1, #3]; str r4, [r0, #12]
  0xE3A01403, 0xE381185F, // mov r1, #0x03000000; orr r1, r1, #0x5F0000
  0xE3811B01, //             orr r1, r1, #0x400: 0x035F0400, the Thumb function's copy at 0x03000400 again
  0xE5914000, 0xE5804010, // +0x38 ldr r4, [r1]; str r4, [r0, #16]
  0xE1D140B2, 0xE5804014, // +0x40 ldrh r4, [r1, #2]; str r4, [r0, #20]
  0xE3A03402, 0xE5834010, // mov r3, #0x02000000; str r4, [r3, #16]
  0xE3833834, //             orr r3, r3, #0x340000: 0x02340000, the slow work memory's start again
  0xE5D34011, 0xE5804018, // +0x54 ldrb r4, [r3, #17]; str r4, [r0, #24]
  0xE12FFF1E, //             bx lr
];
const ARM_LOADS = [[0x0C, 32, 0x00020010], [0x14, 16, 0x00020012], [0x1C, 8, 0x10000001], [0x24, 32, 0x00020013], [0x38, 32, 0x035F0400], [0x40, 16, 0x035F0402], [0x54, 8, 0x02340011]];
// where the program keeps what it read: each run of the Thumb function 32 bytes on from the last, then the ARM one's
const READS = { address: 0x03000100, bytes: 0x80 };
const ROWS = [['Thumb in the cartridge', 0], ['Thumb in the fast work memory, at a word', 8], ['Thumb in the fast work memory, at a word\'s second half', 16], ['ARM in the cartridge', 24]];

// the start, ARM at 0x080000C0, its constants after it
const start = () => {
  const code = [], pool = [];
  const ldr = (rd, value) => code.push({ rd, value });
  const call = to => { ldr(7, to); code.push(0xE1A0E00F, 0xE12FFF17); }; // mov lr, pc; bx r7
  const copy = to => {
    ldr(8, THUMB); ldr(9, to);
    // mov r10, #48; ldrh r11, [r8], #2; strh r11, [r9], #2; subs r10, r10, #2; bne back to the ldrh
    code.push(0xE3A0A000 | THUMB_CODE.length * 2, 0xE0D8B0B2, 0xE0C9B0B2, 0xE25AA002, 0x1AFFFFFB);
  };
  ldr(0, READS.address);
  call(THUMB + 1);
  code.push(0xE2800020); // add r0, r0, #32
  IN_WORK.forEach(copy);
  for (const at of IN_WORK) { call(at + 1); code.push(0xE2800020); }
  call(ARM);
  code.push(0xEAFFFFFE); // b .
  const at = 0x080000C0, poolAt = at + 4 * code.length;
  return code.map((op, i) => {
    if (typeof op === 'number') return op;
    let slot = pool.indexOf(op.value);
    if (slot < 0) slot = pool.push(op.value) - 1;
    return 0xE59F0000 | op.rd << 12 | (poolAt + 4 * slot - (at + 4 * i + 8));
  }).concat(pool);
};

let failed = 0;
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failed++;
};
const words = (bytes, from, count) => Array.from({ length: count }, (_, i) => bytes.readUInt32LE(from + 4 * i));
const hex = n => `0x${n.toString(16).toUpperCase()}`;
const rowOf = (reads, [, from]) => reads.slice(from, from + (from === 24 ? ARM_LOADS.length : THUMB_LOADS.length));
const show = reads => ROWS.map(row => `${row[0]}: ${rowOf(reads, row).map(hex).join(', ')}`).join('; ');

ensureOriginal(console.log);
mkdirSync(WORK, { recursive: true });
console.log('Loads where the console has no memory, and past the work memories\' ends, through the GBA kit, beside the reference emulator, on a made-up program:');

const { rom } = madeUpGame({ size: 0x400 });
start().forEach((word, i) => rom.writeUInt32LE(word >>> 0, 0xC0 + 4 * i));
THUMB_CODE.forEach((half, i) => rom.writeUInt16LE(half, THUMB - CARTRIDGE + 2 * i));
ARM_CODE.forEach((word, i) => rom.writeUInt32LE(word >>> 0, ARM - CARTRIDGE + 4 * i));
const cartridge = join(WORK, 'cartridge.gba');
writeFileSync(cartridge, rom);
const ran = await runOriginal({ copy: cartridge, frames: 3, buttons: [0, 0, 0], memory: { spec: memorySpec([READS], 2) } });
const theirs = words(Buffer.from(ran.memory.bytes), 0, READS.bytes / 4);
const [inCartridge, atWord, atHalf] = ROWS.map(row => rowOf(theirs, row));
check(theirs.every((w, i) => w || (i % 8) >= THUMB_LOADS.length) && inCartridge.some((w, i) => w !== atWord[i]) && atWord.some((w, i) => w !== atHalf[i]),
  `in mGBA, each load gives the code after it, by where the code is, and the last three what the work memories hold: ${show(theirs)}`);

// the same loads through the kit, with the cartridge and the Thumb function's two copies where the console has them
const run = join(WORK, 'run.c');
const loads = (list, base) => list.map(([at, width, address], i) => `  to[${i}] = gba_load${width}(0x${address.toString(16)}u, ${base} + 0x${at.toString(16)}u);`).join('\n');
writeFileSync(run, `#include "kit.h"
#include "bus.h"
const uint8_t *kit_copy;
uint32_t kit_copy_size;
static uint8_t copy[0x${rom.length.toString(16)}];
__attribute__((export_name("copy_at"))) uint8_t *copy_at(void) {
  unsigned have = __builtin_wasm_memory_size(0), need = (0x03008000u + 65535) / 65536;
  if (have < need) __builtin_wasm_memory_grow(0, need - have);
  kit_copy = copy;
  kit_copy_size = sizeof copy;
  return copy;
}
static void thumb(uint32_t *to, uint32_t at) {
${loads(THUMB_LOADS, '(at | 1)')}
}
__attribute__((export_name("run"))) void run(void) {
  uint32_t *to = (uint32_t *)0x${READS.address.toString(16)}u;
  thumb(to, 0x${THUMB.toString(16)}u);
${IN_WORK.map((at, i) => `  thumb(to + ${8 * (i + 1)}, 0x${at.toString(16)}u);`).join('\n')}
  to += 24;
  *(uint32_t *)0x02000010u = 0x${THUMB_CODE[1].toString(16)}u;
${loads(ARM_LOADS, `0x${ARM.toString(16)}u`)}
}
`);
const out = join(WORK, 'run.wasm');
await buildWasm([run, join(REPO, 'kit', 'gba', 'c', 'bus.c'), join(REPO, 'kit', 'c', 'libc.c')], out, { folders: [join(REPO, 'kit', 'c'), join(REPO, 'kit', 'gba', 'c')], flags: ['-funsigned-char'] });
const imports = { env: new Proxy({}, { get: (_, n) => () => { throw new Error(`called ${String(n)}`); } }) };
const { instance } = await WebAssembly.instantiate(readFileSync(out), imports);
const memory = () => Buffer.from(instance.exports.memory.buffer);
const copyAt = instance.exports.copy_at();
rom.copy(memory(), copyAt);
for (const at of IN_WORK) THUMB_CODE.forEach((half, i) => memory().writeUInt16LE(half, at + 2 * i));
instance.exports.run();
const mine = words(memory(), READS.address, READS.bytes / 4);
const same = ROWS.every(row => rowOf(mine, row).every((w, i) => w === rowOf(theirs, row)[i]));
check(same, `through the kit, the same: ${show(mine)}`);

if (failed) {
  console.log(`${failed} failed.`);
  process.exit(1);
}
console.log('All passed.');

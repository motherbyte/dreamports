// npm run test:clock: the GBA kit's clock (kit/gba/c/clock.c) measured against the reference emulator, with a program
// of the project's own (clock/power-on.s), so it needs nobody's copy of any game. The program is assembled by the
// tools' own assembler into a made-up cartridge, and clock-check (tools/gba/clock-check.c) runs it in mGBA and the
// clock beside it, an instruction at a time: every instruction has to start at the same time by the clock as in the
// emulator, and every frame has to end after the same instruction, or the same step of the BIOS's own code. The
// program keeps the console busy across its frames' ends as a game's power-on does, so the test also has to find a
// frame that ends while a DMA holds the processor, and one that ends inside the BIOS's CpuSet. Then the program turns
// its interrupts on, and the clock has to take each one the emulator does, before the same instruction: the V-blank's
// out of the BIOS's wait for it, and a timer's in the middle of running code and out of the BIOS's waits, with the
// BIOS's code to the program's handler and back timed by the clock alone.
//
// The clock keeps a frame's instructions as it times them, as tools/gba/original.c keeps those the emulator runs, for
// `prove --time`, and with the clock told every one the two lists have to be the same. The original's are kept at their
// time from power-on, a frame past 2^32 cycles too.
//
// And in one run of many instructions, as a game's C times a stretch at once, where the frame's end and then the
// V-blank's interrupt both fall (clock/frame-before-interrupt.c), the frame is over before the handler starts, as on the
// console and as when the two fall in two runs.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { buildWasm } from '../lib/c.mjs';
import { CLOCK, build, isBuilt, isClockBuilt } from '../gba/build.mjs';
import { assemble } from '../gba/thumb.mjs';
import { madeUpGame } from './made-up-game.mjs';
import { runOriginal } from '../gba/original.mjs';
import { compareTimes, instructionsOf } from '../lib/time-check.mjs';

const HERE = fileURLToPath(new URL('./clock/', import.meta.url));
const WORK = join(LOCAL, 'tmp', 'clock-test');
// where the program starts in the cartridge, after its header and the start that jumps to it, and how many frames
const MAIN = 0x200, FRAMES = 14;
// the first frame's end, as the emulator's display reaches its V-blank after power-on (clock.c)
const FIRST_FRAME_END = 117 + 224 + (160 - 127) * 1232;

let failed = 0;
const check = (ok, what) => {
  console.log(`  ${ok ? 'ok' : 'FAILED'}: ${what}`);
  if (!ok) failed++;
};

if (!isBuilt() || !isClockBuilt()) build();
mkdirSync(WORK, { recursive: true });

// the cartridge: the made-up game's header, an ARM start that jumps to the program in Thumb, and the program. It's
// 512 KB, as mGBA takes one of 256 KB or less for a program sent over the link cable, which runs from the work memory
const { rom } = madeUpGame({ size: 0x80000 });
[0xE59F0000, 0xE12FFF10, 0x08000000 + MAIN + 1].forEach((word, i) => rom.writeUInt32LE(word, 0xC0 + 4 * i));   // ldr r0, [pc]; bx r0
const { sections, symbols } = assemble(readFileSync(join(HERE, 'power-on.s'), 'utf8'));
// the interrupt handler the BIOS jumps to, in ARM code as it comes from there, as a cartridge's own dispatcher starts:
// IF read by halfword, an interrupt the program never raises looked for, with a branch its condition never lets go,
// and IF written with nothing to acknowledge, by halfword; then on to the program's own handler in Thumb, which goes
// back to the BIOS itself
const HANDLER = 0xCC, interrupt = symbols.get('interrupt')?.at;
if (typeof interrupt !== 'number') throw new Error('the program has no handler named interrupt');
[
  0xE3A03301, // mov r3, #0x04000000
  0xE2833C02, // add r3, r3, #0x200
  0xE1D310B2, // ldrh r1, [r3, #2]
  0xE2110A02, // ands r0, r1, #0x2000: the cartridge's interrupt, which nothing raises
  0x1AFFFFFE, // bne . (never)
  0xE3A00000, // mov r0, #0
  0xE1C300B2, // strh r0, [r3, #2]
  0xE59F0000, // ldr r0, [pc]
  0xE12FFF10, // bx r0
  0x08000000 + MAIN + interrupt + 1,
].forEach((word, i) => rom.writeUInt32LE(word, HANDLER + 4 * i));
Buffer.from(sections['.text'].bytes).copy(rom, MAIN);
// where the program's LZ77 data is in the cartridge, which only the test knows
rom.writeUInt32LE(0x08000000 + MAIN + symbols.get('.Llz').at, MAIN + symbols.get('.Llz_at').at);
const cartridge = join(WORK, 'cartridge.gba');
writeFileSync(cartridge, rom);

console.log('The kit\'s clock beside the reference emulator, on a made-up program\'s power-on:');
// with the instructions of a frame after the program's interrupts are on kept by both, for `prove --time`
const TIMED = 10, timedClock = join(WORK, 'time-clock.bin'), timedOriginal = join(WORK, 'time-original.bin');
rmSync(timedClock, { force: true });
const ran = spawnSync(CLOCK, [cartridge, String(FRAMES)], { encoding: 'utf8', timeout: 120000, env: { ...process.env, DP_TIME_CLOCK: `${TIMED} ${timedClock}` } });
const lines = ran.stdout.trim().split('\n').filter(line => line.startsWith('{')).map(line => JSON.parse(line));
const frames = lines.filter(line => 'frame' in line), total = lines.find(line => 'compared' in line);
check(total && total.compared > 0 && total.differ === 0, `every instruction starts at the same time by the clock as in the emulator: ${total ? `${total.compared} compared, ${total.differ} differ${total.differ ? `, the first at 0x${total.first.pc.toString(16)}, ${total.first.clock} by the clock and ${total.first.emulator} in the emulator` : ''}` : ran.stderr}`);
check(frames.length >= 4 && frames.every(f => f.clock === f.emulator), `and each of its ${frames.length} frames ends after the same instruction: ${frames.map(f => `${f.emulator}${f.clock === f.emulator ? '' : ` (clock ${f.clock})`}`).join(', ')}`);
check(frames[0] && frames[0].emulator - FIRST_FRAME_END > 1000, `frame 0 ends after a DMA that holds the processor past its end, ${frames[0] ? frames[0].emulator - FIRST_FRAME_END : '?'} cycles`);
check(frames.some(f => f.pc < 0x4000), `and a frame ends inside the BIOS's CpuSet: frame ${frames.findIndex(f => f.pc < 0x4000)}`);
check(total?.lines && total.lines.clock >= 160 * (FRAMES - 1) && total.lines.differ === 0, `the clock says each of the picture's lines is drawn when the emulator draws it, as its H-blank starts: ${total?.lines ? `${total.lines.clock} lines, ${total.lines.differ} differ${total.lines.differ ? `, the first the ${total.lines.first}th, at ${total.lines.clockAt} by the clock and ${total.lines.emulatorAt} in the emulator` : ''}` : '?'}`);
// each DMA a line's H-blank starts, which a game that makes its channels' copies itself makes as the clock says
// (gba_clock_on_line_copy): the emulator's reads its first value 3 cycles after the line is drawn, or later when held
check(total?.copies && total.copies.clock > 100 && total.copies.differ === 0, `and that each copy a line's H-blank starts reads its first value when the emulator's does: ${total?.copies ? `${total.copies.clock} copies, ${total.copies.differ} differ${total.copies.differ ? `, the first the ${total.copies.first}th, at ${total.copies.clockAt} by the clock and ${total.copies.emulatorAt} in the emulator` : ''}` : '?'}`);
// the DMA channels' controls the clock holds, which a game that runs a channel's copies itself asks it for at each line
// (gba_clock_dma_control): each the emulator's as the line is drawn, with the program's H-blank DMA 0, V-blank DMA 2 and
// the sound's DMA 1 each on for some of them
const dmaOn = (n, timing) => (total?.dma?.on >> (n * 4 + timing)) & 1;
check(total?.dma && total.dma.lines >= 160 * (FRAMES - 1) && total.dma.differ === 0 && dmaOn(0, 2) && dmaOn(2, 1) && dmaOn(1, 3),
  `the clock holds each DMA channel's control as the emulator does as each line is drawn, the repeating H-blank and V-blank ones and the sound's among them: ${total?.dma ? `${total.dma.lines} lines, ${total.dma.differ} controls differ${total.dma.differ ? `, the first channel ${total.dma.first % 4}'s at the ${Math.floor(total.dma.first / 4)}th line, 0x${total.dma.emulator.toString(16)} in the emulator and 0x${total.dma.clock.toString(16)} by the clock` : ''}, on: H-blank 0 ${dmaOn(0, 2)}, V-blank 2 ${dmaOn(2, 1)}, sound 1 ${dmaOn(1, 3)}` : '?'}`);
check(total && total.interrupts > 20 && total.unasked === 0 && total.missed === 0, `the clock takes each interrupt the emulator does, before the same instruction, and no other: ${total ? `${total.interrupts} taken, ${total.unasked} the emulator didn't take, ${total.missed} missed` : '?'}`);
const waits = frames.filter(f => f.pc === 0x18);
check(waits.length >= 2, `and frames end at the BIOS's interrupt vector, the processor woken from a wait by the V-blank: ${waits.map(f => f.frame).join(', ')}`);
check(ran.status === 0, `clock-check says the same (it exits with ${ran.status})`);

// the frame's instructions as the program that runs the original keeps them, beside those the clock kept: with the
// clock told every instruction, the two have to be the same, each at the same time (tools/lib/time-check.mjs)
await runOriginal({ copy: cartridge, frames: FRAMES, buttons: new Array(FRAMES).fill(0), env: { DP_TIME: `${TIMED} ${timedOriginal}` } });
const listOf = file => { const bytes = existsSync(file) ? readFileSync(file) : Buffer.alloc(0); return instructionsOf(new Uint32Array(bytes.buffer, bytes.byteOffset, bytes.length >> 2)); };
const timed = compareTimes(listOf(timedOriginal), listOf(timedClock));
check(timed.original > 1000 && timed.both === timed.original && timed.told === timed.original && !timed.untimed.length && !timed.elsewhere && !timed.earlier,
  `frame ${TIMED}'s instructions, kept by the clock and by the program that runs the original, are the same, each at the same time: ${timed.original} by the original, ${timed.told} by the clock, ${timed.both} the same${timed.earlier ? `, the first at another time 0x${timed.earlier.at.toString(16)}` : ''}${timed.elsewhere ? `, the first elsewhere 0x${timed.elsewhere.told.toString(16)}` : ''}`);

// and a frame past 2^32 cycles, as a long recording reaches: the program that runs the original keeps its time from
// power-on, though the emulator's own count is 32 bits, so each instruction starts after the frame before ended and
// before the next does, in order
const LONG = 15400, FRAME = 280896, longOriginal = join(WORK, 'time-long.bin');
await runOriginal({ copy: cartridge, frames: LONG, buttons: new Array(LONG).fill(0), env: { DP_TIME: `${LONG - 1} ${longOriginal}` } });
const long = listOf(longOriginal), longFrom = FIRST_FRAME_END + (LONG - 2) * FRAME, longTo = FIRST_FRAME_END + LONG * FRAME;
check(long.length > 1000 && long[0].when > 2 ** 32 && long.every((each, i) => each.when >= longFrom && each.when < longTo && (!i || each.when >= long[i - 1].when)),
  `frame ${LONG - 1}'s instructions, past 2^32 cycles, each start at their time from power-on: ${long.length} of them, from ${long[0]?.when} to ${long.at(-1)?.when}, where the frame runs from ${longFrom} to about ${longTo - FRAME}`);

// a frame the clock isn't told of, as a game leaves between the stretches it times: it goes on from the emulator's
// time after it, and has to keep the emulator's time from there, the timer and the sound's DMA brought up to it
// (a frame of the program's loop that waits for nothing, before its interrupts: the clock times a whole CpuSet as
// it's called, so one can't be left out of it)
const SKIPPED = 5;
const again = spawnSync(CLOCK, [cartridge, String(FRAMES), String(SKIPPED)], { encoding: 'utf8', timeout: 120000 });
const after = again.stdout.trim().split('\n').filter(line => line.startsWith('{')).map(line => JSON.parse(line));
const sum = after.find(line => 'compared' in line), ends = after.filter(line => 'frame' in line && line.frame > SKIPPED);
check(ends.length >= 2 && ends.every(f => f.clock === f.emulator) && again.status === 0, `the frames after it end after the same instruction, each under its own number by the clock's count, and the clock says it's stopped and running when it is: ${ends.map(f => `${f.frame}: ${f.emulator}${f.clock === f.emulator ? '' : ` (clock ${f.clock})`}`).join(', ')}`);
check(sum && sum.compared > 0 && sum.compared < total.compared && sum.differ === 0, `with frame ${SKIPPED} left untimed and the clock resumed after it, every instruction it's told of still starts at the emulator's time: ${sum ? `${sum.compared} compared, ${sum.differ} differ${sum.differ ? `, the first at 0x${sum.first.pc.toString(16)}, ${sum.first.clock} by the clock and ${sum.first.emulator} in the emulator` : ''}` : again.stderr}`);

// one run that a frame's end and then the V-blank's interrupt fall in: the game's wait ends the frame first
const kitFolders = [join(REPO, 'kit', 'c'), join(REPO, 'kit', 'gba', 'c')];
const order = join(WORK, 'frame-before-interrupt.wasm');
await buildWasm([join(HERE, 'frame-before-interrupt.c'), join(kitFolders[1], 'clock.c'), join(kitFolders[0], 'libc.c')], order, { folders: kitFolders });
const { instance } = await WebAssembly.instantiate(readFileSync(order), { env: new Proxy({}, { get: (_, name) => () => { throw new Error(`called ${String(name)}`); } }) });
const seen = instance.exports.run(), ended = instance.exports.ended();
check(ended === 1 && seen === 1, `in one run, the frame that ended before the V-blank's interrupt is over when the handler starts: ${ended} frame${ended === 1 ? '' : 's'} ended, ${seen} of them before the handler`);

// ARM block transfers, multiply timing, and a taken EQ branch tested directly against the emulator
const armRom = madeUpGame({ size: 0x80000 }).rom;
[
  0xE3A0D403, // mov sp, #0x03000000
  0xE28DDC7F, // add sp, sp, #0x7F00
  0xE92D0030, // stmdb sp!, {r4, r5}
  0xE3A04901, // mov r4, #0x4000 (2-cycle mul Rs)
  0xE3A05003, // mov r5, #3
  0xE0060495, // mul r6, r5, r4
  0xE0876495, // umull r6, r7, r5, r4
  0xE3550003, // cmp r5, #3
  0x0A000000, // beq +0 (skips next word)
  0xE1A00000, // nop (skipped)
  0xE8BD0030, // ldmia sp!, {r4, r5}
  0xEB000000, // bl +0 (callee at next word)
  0xEAFFFFFE, // b .
  0xE12FFF1E, // bx lr (GBA_CLOCK_BACK)
].forEach((word, i) => armRom.writeUInt32LE(word, 0xC0 + 4 * i));
const armCartridge = join(WORK, 'arm-ops.gba');
writeFileSync(armCartridge, armRom);
const armRun = spawnSync(CLOCK, [armCartridge, '2'], { encoding: 'utf8', timeout: 120000 });
const armLines = armRun.stdout.trim().split('\n').filter(line => line.startsWith('{')).map(line => JSON.parse(line));
const armTotal = armLines.find(line => 'compared' in line);
check(armRun.status === 0 && armTotal && armTotal.compared > 20 && armTotal.differ === 0,
  `ARM block moves, multiply/umull timing, taken EQ branch, and bx lr match the emulator: ${armTotal ? `${armTotal.compared} compared, ${armTotal.differ} differ${armTotal.differ ? `, first at 0x${armTotal.first.pc.toString(16)}, clock ${armTotal.first.clock} vs emulator ${armTotal.first.emulator}` : ''}` : armRun.stderr}`);

if (failed) {
  console.log(`${failed} failed.`);
  process.exit(1);
}
console.log('The kit\'s clock keeps the emulator\'s time.');

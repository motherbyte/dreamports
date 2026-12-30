// A small PlayStation Portable program of functions, with nothing from any game in it, written here for the function
// check's test (psp-twin.mjs), whose twins in C are psp-twin/game.c. It's relocatable, a PRX naming its sections, as most
// games' programs are, so the tools place it where their emulator does. Its functions, each as a compiler for the
// console's EABI would write it:
//
//   sum(a, b)            a + b
//   fill(to, count, v)   writes v to count bytes from to, a byte at a time
//   lookup(i)            the i-th word of a table, `values`
//   twice(a)             sum(a, a), with ra kept on its stack
//   pick(n)              10, 20 or 30 for 0, 1 or 2, through a table of where each case is, and 0 for the rest
//   bigger(a, b)         the Allegrex's own max
//   middle(x)            the Allegrex's own ext: x's bits 4 to 11
//   clock()              the system's time, through one of the system's functions
//   half(x)              a float times a half, in the floating-point unit's f0
//   scale(x, y)          x times y, which is the console's not-a-number for infinity by zero
//   whole(x)             round.w.s: the whole number below x and a half
//   cut(x)               trunc.w.s
//   floor_of(x)          floor.w.s
//   ceil_of(x)           ceil.w.s
//   nearest(x)           cvt.w.s, in the rounding the control register names
//   less(x, y)           1 when x is less than y, by c.lt.s and bc1t, and 0 when it isn't
//   root(x)              sqrt.s
//   from_whole(n)        cvt.s.w: a whole number as a float
//   leading(x)           clz: how many top bits are 0
//   swapped(x)           wsbh: each half's bytes swapped
//   reversed(x)          bitrev: the bits the other way round
//   quotient(a, b)       div, with what the console gives for a division by zero
//   rest(a, b)           div's remainder, in HI
//   dot(a, b, c, d)      a times b plus c times d, by mult and the Allegrex's madd, the low word
//   turned(x, n)         rotrv: x turned right by n
//   inverse_square(v)    one over the four floats at v dotted with themselves, by the vector unit: lv.q, vdot.q,
//                        vrcp.s and mfv
//   reciprocal()         one over the vector unit's S000, vrcp.s and mfv
//   spin(angle)          the vector unit's sine and cosine of a float, mtv, vsin.s and vcos.s, left in its registers
//   sums_of_four(s, t)   every sum, difference, product and quotient the vector unit makes of quads, of the s-th and the
//                        t-th of 16 matrices whose lanes are no number (NaN) or a float, each its own, left in its
//                        registers: which of two that are no number is kept is part of what the console gives
//   sums_of_fewer(s, t)  the same of triples, pairs and singles
//   start                the program's start, which comes straight back

import { A0, A1, A2, NOP, RA, SP, T0, T1, T2, V0, ZERO, addiu, addu, beq, call, here, jal, jr, la, lw, pspProgram, sll, sw } from './made-up-psp.mjs';
import { C, M, S, lvq, mfv, mtv, vadd, vavg, vbfy1, vbfy2, vcos, vcrs, vcrsp, vdet, vdiv, vdot, vfad, vhdp, vmmul, vmscl, vmul, vocp, vqmul, vrcp,
  vscl, vsgn, vsin, vsocp, vsub, vtfm, vtfm2, vtfm3 } from './made-up-psp-vfpu.mjs';

const word = (op, rs, rt, value) => (op << 26 | rs << 21 | rt << 16 | (value & 0xFFFF)) >>> 0;
const sb = (rt, offset, base) => word(0x28, base, rt, offset);
const sltiu = (rt, rs, value) => word(0x0B, rs, rt, value);
const max = (rd, rs, rt) => (rs << 21 | rt << 16 | rd << 11 | 0x2C) >>> 0;
const ext = (rt, rs, position, size) => (0x1F << 26 | rs << 21 | rt << 16 | (size - 1) << 11 | position << 6) >>> 0;
const b = name => beq(ZERO, ZERO, name);
const special = (rs, rt, rd, sa, funct) => (rs << 21 | rt << 16 | rd << 11 | sa << 6 | funct) >>> 0;
const clz = (rd, rs) => special(rs, 0, rd, 0, 0x16);
const div = (rs, rt) => special(rs, rt, 0, 0, 0x1A), mult = (rs, rt) => special(rs, rt, 0, 0, 0x18), madd = (rs, rt) => special(rs, rt, 0, 0, 0x1C);
const mflo = rd => special(0, 0, rd, 0, 0x12), mfhi = rd => special(0, 0, rd, 0, 0x10);
const rotrv = (rd, rt, rs) => special(rs, rt, rd, 1, 0x06);
const bshfl = (rd, rt, kind) => (0x1F << 26 | rt << 16 | rd << 11 | kind << 6 | 0x20) >>> 0;
const wsbh = (rd, rt) => bshfl(rd, rt, 0x02), bitrev = (rd, rt) => bshfl(rd, rt, 0x14);
// the floating-point unit's: moves to and from it, its sums on single floats, its conversions and its comparison
const COP1 = 0x11 << 26;
const mtc1 = (rt, fs) => (COP1 | 4 << 21 | rt << 16 | fs << 11) >>> 0, mfc1 = (rt, fs) => (COP1 | rt << 16 | fs << 11) >>> 0;
const single = (funct, fd, fs, ft = 0) => (COP1 | 16 << 21 | ft << 16 | fs << 11 | fd << 6 | funct) >>> 0;
const mul = (fd, fs, ft) => single(2, fd, fs, ft), sqrt = (fd, fs) => single(4, fd, fs);
const roundW = (fd, fs) => single(12, fd, fs), truncW = (fd, fs) => single(13, fd, fs), ceilW = (fd, fs) => single(14, fd, fs), floorW = (fd, fs) => single(15, fd, fs);
const cvtWS = (fd, fs) => single(36, fd, fs), cvtSW = (fd, fs) => (COP1 | 20 << 21 | fs << 11 | fd << 6 | 32) >>> 0;
const cLt = (fs, ft) => single(0x3C, 0, fs, ft);
const bc1t = name => ({ op: 0x11, rs: 8, rt: 1, name });
const F0 = 0, F1 = 1, F12 = 12, F13 = 13, A3 = 7;

/** The functions, by name, in the order they're in the program. */
export const NAMES = ['start', 'sum', 'fill', 'lookup', 'twice', 'pick', 'bigger', 'middle', 'clock', 'half', 'scale', 'whole', 'cut', 'floor_of', 'ceil_of',
  'nearest', 'less', 'root', 'from_whole', 'leading', 'swapped', 'reversed', 'quotient', 'rest', 'dot', 'turned', 'inverse_square', 'reciprocal', 'spin', 'sums_of_four', 'sums_of_fewer'];
/** Those that use the floating-point unit, the vector unit or the Allegrex's own instructions. */
export const UNITS = NAMES.slice(NAMES.indexOf('half'));
/** The table `lookup` reads. */
export const VALUES = [11, 22, 33, 44];
/** The matrices the vector unit's sums are of, 16 for S and then 16 for T, four quads each: a lane is no number in the
 *  matrices whose place has its bit, with a sign and bits of its own, and one in three waits to be made quiet. */
export const NANS = Array.from({ length: 32 * 16 }, (_, i) => {
  const place = (i >> 4) & 15, lane = i & 3, sign = (i * 7 + (i >> 4)) % 3 === 0 ? 0x80000000 : 0;
  const float = new Uint32Array(new Float32Array([(i % 29 + 1) * 0.75]).buffer)[0];
  return ((place >> lane & 1 ? (i % 3 ? 0x7FC00000 : 0x7F800000) | (i + 1) : float) | sign) >>> 0;
});
/** What `sums_of_four` and `sums_of_fewer` make of the matrices M000 and M100, their words as psp-twin/game.c has them. */
export const SUMS = {
  sums_of_four: [
    vmmul('q', M(2), M(0), M(1)), vmscl('q', M(3), M(0), S(1, 0, 0)),
    vadd('q', C(4, 0), C(0, 0), C(1, 0)), vmul('q', C(4, 1), C(0, 0), C(1, 0)), vsub('q', C(4, 2), C(0, 0), C(1, 0)), vdiv('q', C(4, 3), C(0, 0), C(1, 0)),
    vqmul('q', C(5, 0), C(0, 0), C(1, 0)),
    vdot('q', S(5, 1, 0), C(0, 0), C(1, 0)), vhdp('q', S(5, 1, 1), C(0, 0), C(1, 0)), vfad('q', S(5, 1, 2), C(0, 0)), vavg('q', S(5, 1, 3), C(0, 0)),
    vtfm('q', C(5, 2), M(0), C(1, 0)), vtfm('t', C(5, 3), M(0), C(1, 0)),
    vscl('q', C(6, 0), C(0, 0), S(1, 0, 0)), vocp('q', C(6, 1), C(0, 0)), vbfy1('q', C(6, 2), C(0, 0)), vbfy2('q', C(6, 3), C(0, 0)),
    vsgn('q', C(7, 0), C(0, 0)), vsocp('p', C(7, 1), C(0, 0)),
  ],
  sums_of_fewer: [
    vmmul('t', M(2), M(0), M(1)), vmmul('p', M(3), M(0), M(1)), vmscl('t', M(4), M(0), S(1, 0, 0)), vmscl('p', M(5), M(0), S(1, 0, 0)),
    vtfm3('t', C(6, 0), M(0), C(1, 0)), vtfm2('p', C(6, 1), M(0), C(1, 0)), vtfm3('p', C(6, 2), M(0), C(1, 0)), vtfm2('s', C(6, 3), M(0), C(1, 0)),
    vadd('t', C(7, 0), C(0, 0), C(1, 0)), vmul('t', C(7, 1), C(0, 0), C(1, 0)), vcrs('t', C(7, 2), C(0, 0), C(1, 0)), vcrsp('t', C(7, 3), C(0, 0), C(1, 0)),
    vdot('t', S(7, 0, 3), C(0, 0), C(1, 0)), vhdp('t', S(7, 1, 3), C(0, 0), C(1, 0)), vdet('p', S(7, 2, 3), C(0, 0), C(1, 0)), vfad('p', S(7, 3, 3), C(0, 0)),
    vadd('p', S(3, 0, 2), C(0, 0), C(1, 0)), vmul('p', S(3, 1, 2), C(0, 0), C(1, 0)), vbfy1('p', S(3, 2, 2), C(0, 0)), vscl('p', S(3, 3, 2), C(0, 0), S(1, 0, 0)),
    vadd('s', S(5, 0, 2), S(0, 0, 0), S(1, 0, 0)), vmul('s', S(5, 1, 2), S(0, 0, 0), S(1, 0, 0)), vsub('s', S(5, 2, 2), S(0, 0, 0), S(1, 0, 0)), vdiv('s', S(5, 3, 2), S(0, 0, 0), S(1, 0, 0)),
  ],
};

/**
 * A second program, for the test of a game whose tasks are its parts (psp-parts.mjs): it sets the screen up, and each
 * frame counts the frame in memory, `count`, and paints the whole framebuffer, `paint`, a red that changes each frame,
 * `red`, for its first 59 frames, and a blue by another function, `blue`, from then on. So each part of its recording
 * runs functions the test knows. `start` is the program's start, which goes round that loop and never comes back.
 * { elf, at }, as madeUpPspTwin's.
 */
export function madeUpPspParts() {
  const VRAM = 0x04000000, WORDS = 512 * 272;
  const li32 = (rt, value) => [word(0x0F, 0, rt, value >>> 16), word(0x0D, rt, rt, value & 0xFFFF)];
  const sllv = (rd, rt, shift) => (rt << 16 | rd << 11 | shift << 6) >>> 0;
  const andi = (rt, rs, value) => word(0x0C, rs, rt, value);
  const or = (rd, rs, rt) => (rs << 21 | rt << 16 | rd << 11 | 0x25) >>> 0;
  const S1 = 17, A3 = 7;
  const code = [
    here('start'),
    addiu(A0, ZERO, 0), addiu(A1, ZERO, 480), addiu(A2, ZERO, 272), ...call('sceDisplaySetMode'),
    ...li32(A0, VRAM), addiu(A1, ZERO, 512), addiu(A2, ZERO, 3), addiu(A3, ZERO, 1), ...call('sceDisplaySetFrameBuf'),
    here('frame'),
    ...call('sceDisplayWaitVblankStart'),
    jal('count'), NOP,
    or(S1, V0, ZERO), sltiu(T0, S1, 60), beq(T0, ZERO, 'use blue'), or(A0, S1, ZERO),
    jal('red'), NOP, b('paint it'), NOP,
    here('use blue'), jal('blue'), NOP,
    here('paint it'), ...li32(A0, VRAM), ...li32(A1, WORDS), or(A2, V0, ZERO), jal('paint'), NOP,
    { jump: 2, name: 'frame' }, NOP,
    here('count'), ...la(T0, 'counter'), lw(V0, 0, T0), addiu(V0, V0, 1), jr(RA), sw(V0, 0, T0),
    here('red'), sllv(V0, A0, 2), andi(V0, V0, 0xFF), ...li32(T0, 0xFF000000), jr(RA), or(V0, V0, T0),
    here('blue'), sllv(V0, A0, 1), andi(V0, V0, 0xFF), sllv(V0, V0, 16), ...li32(T0, 0xFF000000), jr(RA), or(V0, V0, T0),
    here('paint'),
    here('paint loop'), beq(A1, ZERO, 'paint done'), NOP,
    sw(A2, 0, A0), addiu(A1, A1, -1), b('paint loop'), addiu(A0, A0, 4),
    here('paint done'), jr(RA), NOP,
  ];
  return pspProgram({
    code, name: 'parts', relocatable: true, sections: true,
    data: { counter: [0] },
    imports: ['sceDisplaySetMode', 'sceDisplaySetFrameBuf', 'sceDisplayWaitVblankStart'],
  });
}

/** The program: { elf, at }, `at` where each name is once the console has placed it. */
export function madeUpPspTwin() {
  const code = [
    here('start'), jr(RA), NOP,
    here('sum'), jr(RA), addu(V0, A0, A1),
    here('fill'),
    here('fill loop'), beq(A1, ZERO, 'fill done'), NOP,
    sb(A2, 0, A0), addiu(A1, A1, -1), b('fill loop'), addiu(A0, A0, 1),
    here('fill done'), jr(RA), NOP,
    here('lookup'), ...la(T0, 'values'), sll(T1, A0, 2), addu(T0, T0, T1), lw(V0, 0, T0), jr(RA), NOP,
    here('twice'), addiu(SP, SP, -16), sw(RA, 0, SP), jal('sum'), addu(A1, A0, ZERO), lw(RA, 0, SP), jr(RA), addiu(SP, SP, 16),
    here('pick'), sltiu(T0, A0, 3), beq(T0, ZERO, 'pick default'), sll(T1, A0, 2),
    ...la(T2, 'cases'), addu(T1, T1, T2), lw(T1, 0, T1), jr(T1), NOP,
    here('case 0'), jr(RA), addiu(V0, ZERO, 10),
    here('case 1'), jr(RA), addiu(V0, ZERO, 20),
    here('case 2'), jr(RA), addiu(V0, ZERO, 30),
    here('pick default'), jr(RA), addu(V0, ZERO, ZERO),
    here('bigger'), jr(RA), max(V0, A0, A1),
    here('middle'), jr(RA), ext(V0, A0, 4, 8),
    here('clock'), addiu(SP, SP, -16), sw(RA, 0, SP), ...call('sceKernelGetSystemTimeLow'), lw(RA, 0, SP), jr(RA), addiu(SP, SP, 16),
    here('half'), word(0x0F, 0, T0, 0x3F00), mtc1(T0, F1), jr(RA), mul(F0, F12, F1),
    here('scale'), jr(RA), mul(F0, F12, F13),
    here('whole'), roundW(F0, F12), jr(RA), mfc1(V0, F0),
    here('cut'), truncW(F0, F12), jr(RA), mfc1(V0, F0),
    here('floor_of'), floorW(F0, F12), jr(RA), mfc1(V0, F0),
    here('ceil_of'), ceilW(F0, F12), jr(RA), mfc1(V0, F0),
    here('nearest'), cvtWS(F0, F12), jr(RA), mfc1(V0, F0),
    here('less'), cLt(F12, F13), bc1t('less yes'), addiu(V0, ZERO, 1), jr(RA), addiu(V0, ZERO, 0),
    here('less yes'), jr(RA), NOP,
    here('root'), jr(RA), sqrt(F0, F12),
    here('from_whole'), mtc1(A0, F0), jr(RA), cvtSW(F0, F0),
    here('leading'), jr(RA), clz(V0, A0),
    here('swapped'), jr(RA), wsbh(V0, A0),
    here('reversed'), jr(RA), bitrev(V0, A0),
    here('quotient'), div(A0, A1), jr(RA), mflo(V0),
    here('rest'), div(A0, A1), jr(RA), mfhi(V0),
    here('dot'), mult(A0, A1), madd(A2, A3), jr(RA), mflo(V0),
    here('turned'), jr(RA), rotrv(V0, A0, A1),
    here('inverse_square'), lvq(0, 0, A0), vdot('q', 1, 0, 0), vrcp('s', 1, 1), jr(RA), mfv(V0, 1),
    here('reciprocal'), vrcp('s', 1, 0), jr(RA), mfv(V0, 1),
    here('spin'), mtv(A0, 0), vsin('s', 2, 0), jr(RA), vcos('s', 3, 0),
    // each takes S from the first 16 matrices and T from the next, by the low four bits of its two arguments
    ...Object.entries(SUMS).flatMap(([name, words]) => [
      here(name), ...la(T0, 'nans'), word(0x0C, A0, A0, 15), sll(A0, A0, 6), addu(A0, A0, T0), word(0x0C, A1, A1, 15), sll(A1, A1, 6), addu(A1, A1, T0),
      ...[0, 1, 2, 3].flatMap(c => [lvq(C(0, c), 16 * c, A0), lvq(C(1, c), 1024 + 16 * c, A1)]), ...words, jr(RA), NOP,
    ]),
  ];
  const program = pspProgram({
    code, name: 'twins', relocatable: true, sections: true,
    data: { values: VALUES, nans: NANS, cases: [{ address: 'case 0' }, { address: 'case 1' }, { address: 'case 2' }] },
    imports: ['sceKernelGetSystemTimeLow'],
  });
  if (program.at.nans & 15) throw new Error('The vector unit loads a quad from 16 bytes in line, and `nans` is out of it.');
  return program;
}

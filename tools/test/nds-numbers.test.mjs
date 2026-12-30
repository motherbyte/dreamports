// What the Nintendo DS function check can take from a function's own ARM and Thumb code (tools/nds/numbers.mjs),
// on hand-encoded instructions written here, with nothing from any game in them: immediates, literals, folded and
// undone values, and what is left out.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { numbersIn } from '../nds/numbers.mjs';

const sorted = numbers => [...numbers].sort((a, b) => a - b);
const bytesOfWords = words => {
  const bytes = Buffer.alloc(words.length * 4);
  words.forEach((word, index) => bytes.writeUInt32LE(word >>> 0, index * 4));
  return bytes;
};
const bytesOfHalves = halves => {
  const bytes = Buffer.alloc(halves.length * 2);
  halves.forEach((half, index) => bytes.writeUInt16LE(half & 0xFFFF, index * 2));
  return bytes;
};
const offsets = count => Array.from({ length: count }, (_, index) => index * 4);
const arm = (words, points = () => false) => numbersIn(bytesOfWords(words), false, offsets(words.length), points);
const thumb = (halves, points = () => false) => numbersIn(bytesOfHalves(halves), true, Array.from({ length: halves.length }, (_, index) => index * 2), points);

test('ARM immediates: rotated, negative, inverted and bitwise', () => {
  assert.deepEqual(sorted(arm([0xE3A00C12])), [0x1200]); // mov r0, #0x1200 (rotated 8-bit immediate)
  assert.deepEqual(numbersIn(new Uint8Array(bytesOfWords([0xE3A00C12])), false, [0], () => false), [0x1200]);
  assert.deepEqual(sorted(arm([0xE2802005])), sorted([5, -5 >>> 0])); // add r2, r0, #5
  assert.deepEqual(sorted(arm([0xE2413034])), sorted([0x34, -0x34 >>> 0])); // sub r3, r1, #0x34
  assert.deepEqual(sorted(arm([0xE3510034])), sorted([0x34, -0x34 >>> 0])); // cmp r1, #0x34
  assert.deepEqual(sorted(arm([0xE3730034])), sorted([0x34, -0x34 >>> 0])); // cmn r3, #0x34
  assert.deepEqual(sorted(arm([0xE3E04000])), [0xFFFFFFFF]); // mvn r4, #0
  assert.deepEqual(sorted(arm([0xE3C050FF])), [0xFF]); // bic r5, r0, #0xFF, no inverse
  assert.deepEqual(sorted(arm([
    0xE200607F, // and r6, r0, #0x7F
    0xE3807080, // orr r7, r0, #0x80
    0xE2208055, // eor r8, r0, #0x55
    0xE3100011, // tst r0, #0x11
    0xE3300066, // teq r0, #0x66
  ])), sorted([0x7F, 0x80, 0x55, 0x11, 0x66]));
  assert.deepEqual(sorted(arm([0x02810022])), sorted([0x22, -0x22 >>> 0])); // addeq r0, r1, #0x22
});

test('Thumb immediates: moves, compares, adds and subtracts', () => {
  assert.deepEqual(sorted(thumb([0x2080])), [0x80]); // movs r0, #0x80
  assert.deepEqual(sorted(thumb([0x2834])), sorted([0x34, -0x34 >>> 0])); // cmp r0, #0x34
  assert.deepEqual(sorted(thumb([0x3034])), sorted([0x34, -0x34 >>> 0])); // adds r0, #0x34
  assert.deepEqual(sorted(thumb([0x3834])), sorted([0x34, -0x34 >>> 0])); // subs r0, #0x34
  assert.deepEqual(sorted(thumb([0x1D48])), sorted([5, -5 >>> 0])); // adds r0, r1, #5
  assert.deepEqual(sorted(thumb([0x1F48])), sorted([5, -5 >>> 0])); // subs r0, r1, #5
});

test('sp, pc, Thumb address offsets and load/store offsets are left out', () => {
  assert.deepEqual(arm([0xE24DD008]), []); // sub sp, sp, #8
  assert.deepEqual(arm([0xE28D0040]), []); // add r0, sp, #0x40
  assert.deepEqual(arm([0xE5910040]), []); // ldr r0, [r1, #0x40]
  assert.deepEqual(arm([0xE5010004]), []); // str r0, [r1, #-4]
  assert.deepEqual(thumb([0xB004, 0xB084, 0xA804, 0xA003, 0x6848, 0x6048, 0x9802]), []);
  // push/sub sp #imm, add r0, sp, #imm, adr r0, #imm, ldr/str offsets, ldr [sp, #imm]
});

test('literals beside ARM and Thumb code are read when inside the bytes', () => {
  const armBytes = Buffer.alloc(20);
  armBytes.writeUInt32LE(0xE59F0008, 0); // ldr r0, [pc, #8]: pc is 8, literal at 16
  armBytes.writeUInt32LE(0xCAFEBABE, 16);
  assert.deepEqual(numbersIn(armBytes, false, [0], () => false), [0xCAFEBABE]);

  const negative = Buffer.alloc(12);
  negative.writeUInt32LE(0xDEADBEEF, 0); // data before the instruction
  negative.writeUInt32LE(0xE51F000C, 4); // ldr r0, [pc, #-12]: pc is 12, literal at 0
  assert.deepEqual(numbersIn(negative, false, [4], () => false), [0xDEADBEEF]);

  const thumbBytes = Buffer.alloc(16);
  thumbBytes.writeUInt16LE(0x4802, 0); // ldr r0, [pc, #8]: (0 + 4) & ~3 + 8 = 12
  thumbBytes.writeUInt32LE(0x12345678, 12);
  assert.deepEqual(numbersIn(thumbBytes, true, [0], () => false), [0x12345678]);

  const thumbAligned = Buffer.alloc(12);
  thumbAligned.writeUInt16LE(0x4801, 2); // at 2: ldr r0, [pc, #4]: (2 + 4) & ~3 + 4 = 8
  thumbAligned.writeUInt32LE(0x0BADF00D, 8);
  assert.deepEqual(numbersIn(thumbAligned, true, [2], () => false), [0x0BADF00D]);
});

test('a literal outside the bytes is not read', () => {
  const armBytes = Buffer.alloc(8);
  armBytes.writeUInt32LE(0xE59F0008, 0); // ldr r0, [pc, #8]: target 16 is past 8 bytes
  assert.deepEqual(numbersIn(armBytes, false, [0], () => false), []);
  const before = Buffer.alloc(8);
  before.writeUInt32LE(0xE51F0020, 0); // ldr r0, [pc, #-32]: target -24 is before the bytes
  assert.deepEqual(numbersIn(before, false, [0], () => false), []);
  const thumbBytes = Buffer.alloc(4);
  thumbBytes.writeUInt16LE(0x4802, 0); // ldr r0, [pc, #8]: target 12 is past 4 bytes
  assert.deepEqual(numbersIn(thumbBytes, true, [0], () => false), []);
});

test('pointer values are left out, from immediates and literals', () => {
  const isPointer = value => value === 0x02000000 || value === 0x02001234;
  assert.deepEqual(sorted(arm([0xE3A00402, 0xE3A01C12], isPointer)), [0x1200]);
  // mov r0, #0x02000000 (pointer); mov r1, #0x1200
  const bytes = Buffer.alloc(20);
  bytes.writeUInt32LE(0xE59F0008, 0); // ldr r0, [pc, #8]: literal at 16
  bytes.writeUInt32LE(0x02001234, 16);
  assert.deepEqual(numbersIn(bytes, false, [0], isPointer), []);
});

test('ARM numbers made across instructions, and condition forgets a destination', () => {
  assert.deepEqual(sorted(arm([0xE3A00C12, 0xE2800034])), sorted([0x1200, 0x34, -0x34 >>> 0, 0x1234]));
  // mov r0, #0x1200; add r0, r0, #0x34
  assert.deepEqual(sorted(arm([0xE3A00C12, 0xE3800034])), sorted([0x1200, 0x34, 0x1234]));
  // mov r0, #0x1200; orr r0, r0, #0x34
  assert.deepEqual(sorted(arm([0xE3A00C12, 0xE2400034])), sorted([0x1200, 0x34, -0x34 >>> 0, 0x11CC]));
  // mov r0, #0x1200; sub r0, r0, #0x34
  assert.deepEqual(sorted(arm([0xE3A00C12, 0xE3C00C02])), sorted([0x1200, 0x200, 0x1000]));
  // mov r0, #0x1200; bic r0, r0, #0x200
  assert.deepEqual(sorted(arm([0xE3A00C12, 0xE2200034])), sorted([0x1200, 0x34, 0x1234]));
  // mov r0, #0x1200; eor r0, r0, #0x34
  assert.deepEqual(sorted(arm([0xE3E000FF, 0xE2200034])), sorted([0xFFFFFF00, 0x34, 0xFFFFFF34]));
  // mvn r0, #0xFF; eor r0, r0, #0x34
  assert.deepEqual(sorted(arm([0xE2454C12, 0x02811004, 0xE3540034])), sorted([
    0x1200, -0x1200 >>> 0, 4, -4 >>> 0, // sub r4, r5, #0x1200; addeq r1, r1, #4; cmp r4, #0x34
    0x34, -0x34 >>> 0, (0x34 + 0x1200) >>> 0,
  ]));
  // the conditional add to r1 does not know r4, while r4 keeps its offset
});

test('Thumb numbers made across instructions', () => {
  assert.deepEqual(sorted(thumb([0x2080, 0x0140])), sorted([0x80, 0x1000])); // movs r0, #0x80; lsls r0, r0, #5
  assert.deepEqual(sorted(thumb([0x2080, 0x4240])), sorted([0x80, 0xFFFFFF80])); // movs r0, #0x80; negs r0, r0
  assert.deepEqual(sorted(thumb([0x2080, 0x43C0])), sorted([0x80, 0xFFFFFF7F])); // movs r0, #0x80; mvns r0, r0
  assert.deepEqual(sorted(thumb([0x2080, 0x3034])), sorted([0x80, 0x34, -0x34 >>> 0, 0xB4]));
  // movs r0, #0x80; adds r0, #0x34
  assert.deepEqual(sorted(thumb([0x2080, 0x3834])), sorted([0x80, 0x34, -0x34 >>> 0, 0x4C]));
  // movs r0, #0x80; subs r0, #0x34
});

test('a compare of an offset value gives the value before the offset', () => {
  assert.deepEqual(sorted(arm([0xE2401C12, 0xE3510034])), sorted([
    0x1200, -0x1200 >>> 0, 0x34, -0x34 >>> 0, 0x1234,
  ])); // sub r1, r0, #0x1200; cmp r1, #0x34
  assert.deepEqual(sorted(arm([0xE2801C12, 0xE3510034])), sorted([
    0x1200, -0x1200 >>> 0, 0x34, -0x34 >>> 0, -0x11CC >>> 0,
  ])); // add r1, r0, #0x1200; cmp r1, #0x34
  assert.deepEqual(sorted(arm([0xE2401C12, 0xE3710034])), sorted([
    0x1200, -0x1200 >>> 0, 0x34, -0x34 >>> 0, 0x11CC,
  ])); // sub r1, r0, #0x1200; cmn r1, #0x34
  assert.deepEqual(sorted(arm([0xE2801C01, 0xE2411020, 0xE2512000])), sorted([
    0x100, -0x100 >>> 0, 0x20, -0x20 >>> 0, 0, -0xE0 >>> 0,
  ])); // add r1, r0, #0x100; sub r1, r1, #0x20; subs r2, r1, #0
  assert.deepEqual(sorted(arm([0xE2801C01, 0xE2411020, 0xE2712000])), sorted([
    0x100, -0x100 >>> 0, 0x20, -0x20 >>> 0, 0, -0xE0 >>> 0,
  ])); // add r1, r0, #0x100; sub r1, r1, #0x20; rsbs r2, r1, #0
  assert.deepEqual(sorted(thumb([0x3834, 0x2840])), sorted([
    0x34, -0x34 >>> 0, 0x40, -0x40 >>> 0, 0x74,
  ])); // subs r0, #0x34; cmp r0, #0x40
  assert.deepEqual(sorted(thumb([0x1F41, 0x2940])), sorted([
    5, -5 >>> 0, 0x40, -0x40 >>> 0, 0x45,
  ])); // subs r1, r0, #5; cmp r1, #0x40
  assert.deepEqual(sorted(thumb([0x1F41, 0x2234, 0x42D1])), sorted([
    5, -5 >>> 0, 0x34, -0x2F >>> 0,
  ])); // subs r1, r0, #5; movs r2, #0x34; cmn r1, r2
});

test('writes, calls and conditional instructions forget what was known', () => {
  const load = arm([0xE3A00C12, 0xE5910000, 0xE3500034]);
  // mov r0, #0x1200; ldr r0, [r1]; cmp r0, #0x34
  assert.ok(load.includes(0x1200) && load.includes(0x34));
  assert.ok(!load.includes(0x1234));

  const multiply = arm([0xE2450C12, 0xE0000291, 0xE3500034]);
  // sub r0, r5, #0x1200; mul r0, r1, r2; cmp r0, #0x34
  assert.ok(!multiply.includes(0x1234));

  const registerOperand = arm([0xE3A00C12, 0xE0800001, 0xE3500034]);
  // mov r0, #0x1200; add r0, r0, r1 (r1 unknown); cmp r0, #0x34
  assert.deepEqual(sorted(registerOperand), sorted([0x1200, 0x34, -0x34 >>> 0]));

  const multiple = arm([0xE2450C12, 0xE8B10005, 0xE3500034]);
  // sub r0, r5, #0x1200; ldm r1!, {r0, r2}; cmp r0, #0x34
  assert.ok(!multiple.includes(0x1234));

  const conditional = arm([0xE2401C12, 0x02811004, 0xE3510034]);
  // sub r1, r0, #0x1200; addeq r1, r1, #4; cmp r1, #0x34
  assert.ok(!conditional.includes(0x1234));

  for (const call of [0xEB000000, 0xE12FFF33]) { // bl 0; or blx r3
    const called = arm([0xE2450C12, 0xE2454C12, call, 0xE3500034, 0xE3540056]);
    // sub r0, r5, #0x1200; sub r4, r5, #0x1200; call; cmp r0, #0x34; cmp r4, #0x56
    assert.ok(!called.includes(0x1234));
    assert.ok(called.includes(0x1256));
  }

  const thumbLoad = thumb([0x2080, 0x6848, 0x3001]); // movs r0, #0x80; ldr r0, [r1, #4]; adds r0, #1
  assert.ok(!thumbLoad.includes(0x81));
  const thumbCall = thumb([0x1F41, 0xF000, 0xF800, 0x2940]);
  // subs r1, r0, #5; bl; cmp r1, #0x40
  assert.ok(!thumbCall.includes(0x45));
});

test('data among the bytes is not decoded unless its offset is an instruction', () => {
  const armBytes = Buffer.alloc(8);
  armBytes.writeUInt32LE(0xE3A00C12, 0); // mov r0, #0x1200
  armBytes.writeUInt32LE(0xE2802055, 4); // move data standing where add r2, r0, #0x55 would be
  assert.deepEqual(numbersIn(armBytes, false, [0], () => false), [0x1200]);
  assert.ok(numbersIn(armBytes, false, [0, 4], () => false).includes(0x55));

  const thumbBytes = Buffer.alloc(4);
  thumbBytes.writeUInt16LE(0x2080, 0); // movs r0, #0x80
  thumbBytes.writeUInt16LE(0x30AA, 2); // data standing where adds r0, #0xAA would be
  assert.deepEqual(numbersIn(thumbBytes, true, [0], () => false), [0x80]);
  assert.ok(numbersIn(thumbBytes, true, [0, 2], () => false).includes(0xAA));
});

test('20,000 random byte buffers never throw and answer unsigned 32-bit numbers', () => {
  let seed = 0x12345678;
  const next = () => {
    seed ^= seed << 13; seed >>>= 0;
    seed ^= seed >>> 17;
    seed ^= seed << 5; seed >>>= 0;
    return seed;
  };
  const isPointer = value => value >= 0x02000000 && value < 0x03000000;
  for (let n = 0; n < 20000; n++) {
    const length = next() % 65;
    const bytes = Buffer.alloc(length);
    for (let k = 0; k < length; k++) bytes[k] = next() & 0xFF;
    for (const thumb of [false, true]) {
      const step = thumb ? 2 : 4, list = [];
      for (let at = 0; at < length; at += step) if (next() & 1) list.push(at);
      if (next() & 8) list.push(-step, length, length + 1, length - 1);
      const result = numbersIn(bytes, thumb, list, isPointer);
      assert.ok(Array.isArray(result));
      assert.equal(new Set(result).size, result.length);
      for (const value of result) {
        assert.ok(Number.isInteger(value) && value >= 0 && value <= 0xFFFFFFFF, `${value} from buffer ${n}`);
        assert.ok(!isPointer(value));
      }
    }
  }
});

// A Thumb switch function whose literal pool holds a pointer to its own jump table (#2611): pathsLeft must skip the
// pool word holding the table's base address while still discovering every case target listed inside the table.

import { test } from 'node:test';
import { strict as assert } from 'node:assert';
import { pathsLeft } from '../gba/twin.mjs';

test('pathsLeft skips a literal-pool pointer to an in-function Thumb switch table while keeping its cases', () => {
  const base = 0x08001000;
  // Thumb function:
  //   0x00: ldr r1, [pc, #8]   (0x4902 -> loads word at 0x0C, which holds base + 0x10)
  //   0x02: lsl r0, r0, #2     (0x0080)
  //   0x04: add r0, r0, r1     (0x1840)
  //   0x06: ldr r0, [r0, #0]   (0x6800)
  //   0x08: mov pc, r0         (0x4687)
  //   0x0A: mov r0, r0         (0x46C0, alignment pad)
  //   0x0C: .word base + 0x10  (literal pool pointer to jump table)
  //   0x10: .word base + 0x18  (case 0)
  //   0x14: .word base + 0x1C  (case 1)
  //   0x18: mov r0, #0         (0x2000)
  //   0x1A: bx lr              (0x4770)
  //   0x1C: mov r0, #1         (0x2001)
  //   0x1E: bx lr              (0x4770)
  const buf = Buffer.alloc(0x20);
  const halfs = [0x4902, 0x0080, 0x1840, 0x6800, 0x4687, 0x46C0];
  halfs.forEach((op, i) => buf.writeUInt16LE(op, i * 2));
  buf.writeUInt32LE(base + 0x10, 0x0C);
  buf.writeUInt32LE(base + 0x18, 0x10);
  buf.writeUInt32LE(base + 0x1C, 0x14);
  buf.writeUInt16LE(0x2000, 0x18);
  buf.writeUInt16LE(0x4770, 0x1A);
  buf.writeUInt16LE(0x2001, 0x1C);
  buf.writeUInt16LE(0x4770, 0x1E);

  const ran = new Map();
  // Execute entry and case 0, leaving case 1 unrun.
  for (const offset of [0x00, 0x02, 0x04, 0x06, 0x08, 0x18, 0x1A]) ran.set(base + offset, 4);

  const { left } = pathsLeft(buf, base, ran);
  const missed = left.map(([where, why]) => [where.toString(16).toUpperCase().padStart(8, '0'), why]);
  // Neither the literal pool word (0x0C) nor the jump table entries (0x10, 0x14) may appear as unrun instructions.
  assert.deepEqual(missed, [
    ['0800101C', 'never ran'],
    ['0800101E', 'never ran'],
  ]);
});

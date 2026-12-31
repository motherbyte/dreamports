// The calls to the console's BIOS that the garden's program has and the cartridge's hasn't, as it was linked with them from
// their maker's library of stubs. Each is written by hand from the console's instructions as npm run dp -- read prints
// them, which the tools' assembler gives back byte for byte (match).
#include "garden.h"
#ifdef MATCHING
void LZ77UnCompVram(const void *src, void *dest) __attribute__((naked));
void ObjAffineSet(const void *src, void *dest, s32 count, s32 apart) __attribute__((naked));
void SoftResetRom(u32 flags) __attribute__((naked));
#else
#include "stack.h"
#include "time.h"
void console_soft_reset(u32 swi, u32 flags, int garden, u32 r2, u32 r3);
#endif

/** LZ77UnCompVram, 0x0200DB18: the BIOS's LZ77 decompression to the video memory, a halfword at a time (swi 0x12), or
 *  to the colours or the sprites' list, which take halfwords too. */
void LZ77UnCompVram(const void *src, void *dest) {
#ifdef MATCHING
  asm("swi 18\n\tbx lr");
#else
  const u8 *in = (const u8 *)src;
  u32 to = (u32)dest, left = 0x02040000u - (u32)src;
  gba_stack_swi(18, GBA_STACK_NONE);
  if (to >> 24 == 6) gba_lz77_vram(in, left, to & 0x1FFFF);
  else gba_lz77(in, left, dest, in[1] | in[2] << 8 | (u32)in[3] << 16);
  if (gba_clock_swi(0x0200DB18, 18, (u32)src, (u32)dest, 0, NULL) == 0) TIME(0x0200DB1A, 0x0200DB1A, BACK);
#endif
}

#ifndef MATCHING
// The program's own copies of the cartridge's calls (garden_calls.h), whose work is the same, in the console's time from
// where the program has them: 0x0200DB00 ArcTan2, 0x0200DB0C Div, 0x0200DB10 Mod, 0x0200DB1C LZ77UnCompWram, 0x0200DB24
// Sqrt. CpuFastSet, CpuSet and VBlankIntrWait are hardware.c's.
s32 console_div(s32 num, s32 denom);
s32 console_mod(s32 num, s32 denom);
u16 console_arctan2(s32 x, s32 y);

u16 garden_arctan2(s16 x, s16 y) {
  gba_stack_swi(10, GBA_STACK_NONE);
  if (gba_clock_swi(0x0200DB00, 10, (u32)(s32)x, (u32)(s32)y, 0, NULL) == 0) TIME(0x0200DB02, 0x0200DB02, BACK);
  return console_arctan2(x, y);
}

s32 garden_div(s32 number, s32 by) {
  gba_stack_swi(6, GBA_STACK_NONE);
  if (gba_clock_swi(0x0200DB0C, 6, (u32)number, (u32)by, 0, NULL) == 0) TIME(0x0200DB0E, 0x0200DB0E, BACK);
  return console_div(number, by);
}

s32 garden_mod(s32 number, s32 by) {
  gba_stack_swi(6, GBA_STACK_NONE);
  if (gba_clock_swi(0x0200DB10, 6, (u32)number, (u32)by, 0, NULL) == 0) TIME(0x0200DB12, 0x0200DB14, BACK);
  return console_mod(number, by);
}

void garden_lz77_wram(const void *src, void *dest) {
  const u8 *in = (const u8 *)src;
  gba_stack_swi(17, GBA_STACK_NONE);
  gba_lz77(in, 0x02040000u - (u32)src, dest, in[1] | in[2] << 8 | (u32)in[3] << 16);
  if (gba_clock_swi(0x0200DB1C, 17, (u32)src, (u32)dest, 0, NULL) == 0) TIME(0x0200DB1E, 0x0200DB1E, BACK);
}

u16 garden_sqrt(u32 number) {
  gba_stack_swi(8, GBA_STACK_NONE);
  if (gba_clock_swi(0x0200DB24, 8, number, 0, 0, NULL) == 0) TIME(0x0200DB26, 0x0200DB26, BACK);
  return gba_sqrt(number);
}
#endif

/** ObjAffineSet, 0x0200DB20: the BIOS's matrices for sprites (swi 0x0F): `count` of them, each from its size each way and
 *  its angle at `src`, to four halfwords `apart` bytes from each other. The garden turns no sprite, so an angle is
 *  always 0 here. */
void ObjAffineSet(const void *src, void *dest, s32 count, s32 apart) {
#ifdef MATCHING
  asm("swi 15\n\tbx lr");
#else
  const s16 *from = src;
  u8 *to = dest;
  gba_stack_swi(15, GBA_STACK_NONE);
  for (; count > 0; count--, from += 4, to += apart * 4) {
    *(s16 *)to = from[0];
    *(s16 *)(to + apart) = 0;
    *(s16 *)(to + apart * 2) = 0;
    *(s16 *)(to + apart * 3) = from[1];
  }
  if (gba_clock_swi(0x0200DB20, 15, 0, 0, 0, NULL) == 0) TIME(0x0200DB22, 0x0200DB22, BACK);
#endif
}

/** SoftResetRom, 0x0200DB30: the registers `flags` says put back, and the cartridge from its start, as the flag the BIOS
 *  looks at says. It never comes back. */
void SoftResetRom(u32 flags) {
#ifdef MATCHING
  asm("ldr r3, =0x04000208\n"
      "\tmov r2, #0\n"
      "\tstrb r2, [r3, #0]\n"
      "\tldr r3, =0x03007FFA\n"
      "\tmov r2, #0\n"
      "\tstrb r2, [r3, #0]\n"
      "\tsub r3, #0xFA\n"
      "\tmov sp, r3\n"
      "\tswi 1\n"
      "\tswi 0\n"
      "\t.align 2, 0\n"
      "\t.pool");
#else
  TIME(0x0200DB30, 0x0200DB3E, 0x0200DB41, 0x04000208, IW);
  console_soft_reset(0x0200DB40, flags, 0, 0, 0x03007F00);
#endif
}

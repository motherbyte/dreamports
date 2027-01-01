// The BIOS library's two stubs that start the console again: into the cartridge, and into a program in the work memory.
// Each is written by hand from the console's instructions as npm run dp -- read prints them, which the tools' assembler
// gives back byte for byte (match). In a Dreamport the BIOS's work is hardware.c's.
#include "core.h"
#include "screen.h"
#include "time.h"
#ifdef MATCHING
void SoftReset(u32 resetFlags) __attribute__((naked));
void SoftResetExram(u32 resetFlags) __attribute__((naked));
#else
#include "hardware.h"
#endif

/** SoftReset, 0x08097134: the registers `resetFlags` says put back, and the cartridge from its start. It never comes back. */
void SoftReset(u32 resetFlags) {
#ifdef MATCHING
  asm("ldr r3, =0x04000208\n"
      "\tmov r2, #0\n"
      "\tstrb r2, [r3, #0]\n"
      "\tldr r1, =0x03007F00\n"
      "\tmov sp, r1\n"
      "\tswi 1\n"
      "\tswi 0\n"
      "\t.align 2, 0\n"
      "\t.pool");
#else
  TIME(0x08097134, 0x0809713C, 0x0809713F, 0x04000208);
  console_soft_reset(0x0809713E, resetFlags, 0, 0, 0x04000208);
#endif
}

/** SoftResetExram, 0x08097158: the same, but the work memory put back, into the program at 0x02000000, as the flag the
 *  BIOS looks at says. It never comes back. The program is Tiny Chao Garden's, which isn't in the Dreamport yet: until it
 *  is, the cartridge starts again instead. */
void SoftResetExram(u32 resetFlags) {
#ifdef MATCHING
  asm("ldr r3, =0x04000208\n"
      "\tmov r2, #0\n"
      "\tstrb r2, [r3, #0]\n"
      "\tldr r3, =0x03007FFA\n"
      "\tmov r2, #1\n"
      "\tstrb r2, [r3, #0]\n"
      "\tsub r3, #0xFA\n"
      "\tmov sp, r3\n"
      "\tmov r2, #1\n"
      "\tbic r0, r2\n"
      "\tswi 1\n"
      "\tswi 0\n"
      "\t.align 2, 0\n"
      "\t.pool");
#else
  TIME(0x08097158, 0x0809716A, 0x0809716D, 0x04000208, IW);
  console_soft_reset(0x0809716C, resetFlags & ~1u, NULL, 1, 0x03007F00);
#endif
}

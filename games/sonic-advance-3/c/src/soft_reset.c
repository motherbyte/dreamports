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

/** SoftReset, 0x080C71B8: the registers `resetFlags` says put back, and the cartridge from its start. It never comes back. */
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
  TIME(0x080C71B8, 0x080C71C0, 0x080C71C3, 0x04000208);
  console_soft_reset(0x080C71C2, resetFlags, 0, 0, 0x04000208);
#endif
}

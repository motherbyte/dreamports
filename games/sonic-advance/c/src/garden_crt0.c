// The garden's program's own start, in ARM code, as crt0.c has the cartridge's: the jump past what the game tells it, the
// code that sets the processor's stacks and hands over to GardenMain, and its interrupt dispatcher, which it copies to
// the fast work memory.
// It is its instructions, written by hand from the console's instructions as npm run dp -- read prints them, which the
// tools' assembler gives back byte for byte (match). A Dreamport has none of this to run: hardware.c starts the program
// (console_garden_start) and takes its interrupts (console_garden_intr_main).
#include "garden.h"
#ifdef MATCHING
void GardenProgramStart(void) __attribute__((naked));
void GardenIntrMain(void) __attribute__((naked));

// the interrupt dispatcher and the first word it reads after it, with `name` before each of its two places
#define GARDEN_INTR_MAIN(name) \
  "\tmov r12, #67108864\n" \
  "\tadd r3, r12, #512\n" \
  "\tldr r2, [r3, #0]\n" \
  "\tand r1, r2, r2, lsr #16\n" \
  "\tmov r2, #0\n" \
  "\tands r0, r1, #8192\n" \
  "\tstrneb r0, [r3, #-380]\n" \
  name "_cartridge:\n" \
  "\tbne " name "_cartridge\n" \
  "\tands r0, r1, #128\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #1\n" \
  "\tstrneh r0, [r12, #-8]\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #32\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #2\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #4\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #16\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #256\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #2048\n" \
  "\tbne " name "_found\n" \
  "\tadd r2, r2, #4\n" \
  "\tands r0, r1, #4096\n" \
  name "_found:\n" \
  "\tstrh r0, [r3, #2]\n" \
  "\tldr r1, [pc, #16]\n" \
  "\tadd r1, r1, r2\n" \
  "\tldr r0, [r1, #0]\n" \
  "\tbx r0\n" \
  "\t.word 0x03007FFC\n"
#endif

/** 0x02000000, GardenProgramStart: a jump past the three words the game leaves here; the interrupts' stack and then the
 *  program's, each in its mode of the processor, the dispatcher's address where the BIOS looks for it, and GardenMain,
 *  which never comes back; and the dispatcher, for the interrupts that are asked for and on: the cartridge's, which
 *  stops the console, the link cable's, the V-blank's, which it says it has seen to, then each other in turn, the first
 *  acknowledged and its handler from the program's table called. The table's own address, the word after these, the code
 *  map keeps outside every function. */
void GardenProgramStart(void) {
#ifdef MATCHING
  asm("\t.arm\n"
      "\tb .Lgarden_init\n"
      "\t.word 0\n"
      "\t.word 0\n"
      "\t.word 0\n"
      "\t.word 0\n"
      "\t.word 0\n"
      "\t.word 0\n"
      "\t.word 0\n"
      ".Lgarden_init:\n"
      "\tmov r0, #18\n"
      "\tmsr cpsr_cf, r0\n"
      "\tldr sp, [pc, #40]\n"
      "\tmov r0, #31\n"
      "\tmsr cpsr_cf, r0\n"
      "\tldr sp, [pc, #24]\n"
      "\tldr r1, [pc, #184]\n"
      "\tadd r0, pc, #24\n"
      "\tstr r0, [r1, #0]\n"
      "\tldr r1, [pc, #176]\n"
      "\tmov lr, pc\n"
      "\tbx r1\n"
      "\tb .Lgarden_init\n"
      "\t.word 0x03007F00\n"
      "\t.word 0x03007FA0\n"
      GARDEN_INTR_MAIN(".Lgarden_intr")
      "\t.word GardenMain\n");
#endif
}

/** 0x03000000, GardenIntrMain: the dispatcher where the program runs it, copied to the fast work memory, with the
 *  words after it, GardenMain's address and the table's. The code map has its end as a function of its own too, as
 *  it can run with other bytes already over its start: dp:run 168. */
void GardenIntrMain(void) {
#ifdef MATCHING
  asm("\t.arm\n"
      GARDEN_INTR_MAIN(".Lgarden_fast")
      "\t.word GardenMain\n"
      "\t.word 0x03002F90\n");
#endif
}

// The console's hardware for a game made a function at a time, whose every value is where the console has it
// (tools/README.md, The same-memory build): its registers, its DMA channels, its interrupts, its BIOS's work, its save
// chip and its start, each as the console's time reaches it. A version takes it in its proof/libraries.json as
// gba/hardware, and says what's its own game's in console_cartridge.
#ifndef GBA_HARDWARE_H
#define GBA_HARDWARE_H
#include <stdint.h>
#include <stddef.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef volatile u16 vu16;
#include "console_registers.h"

/** A program the console starts and runs: the cartridge's, or one the game put in the work memory. */
struct console_program {
  u32 first;      // its first instruction, 0x08000000 for the cartridge's
  u32 start;      // its start, past its header, in ARM code: the stacks, the handler's address, then its main function
  u32 handler;    // its interrupt handler, whose address the start leaves where the BIOS looks for it
  u32 main_at;    // its main function in the original, and the twin that is it
  void (*main)(void);
  u32 intr_code;  // where the handler runs, which the BIOS jumps to once the game has copied it there, and its work
  void (*intr_main)(void);           // console_intr_main, for the console's library's handler
  void (*const *intr_table)(void);   // the game's table of a function for each interrupt, in the handler's order
  // for a handler of its own, its work where no clock is going: one of the interrupts `pending` seen to and run
  void (*interrupt)(u16 pending);
  // the BIOS library's stubs the console's time knows, and whether their way back is said here (1), or by the stubs
  u32 wait_stub, cpu_set_stub, cpu_fast_set_stub;
  int says_way_back;
};

/** The cartridge's program, which each game gives. */
extern const struct console_program console_cartridge;

// for the game's main.c: the console from power-on, the buttons held this frame, a bit each as KEYINPUT has them when
// they're down, and the cartridge's start, which never comes back (kit_run)
void console_power_on(void);
void console_set_keys(u16 keys);
void console_start(void);

// for a game's widescreen view, both nothing until it gives them: where a layer's scroll really is, when the H-blank's
// copy of the halfword at `src` is one a line's effect said more of (1 and `*true_value` then, else 0), and a soft reset
extern int (*console_line_true)(u32 src, u16 value, int *true_value);
extern void (*console_on_reset)(void);
int console_hblank_copy(u32 *src, u32 *dest, u32 *halfwords);

// the registers, the interrupts and the memories, as a twin asks for them
u16 console_read16(u32 at);
void console_write16(u32 at, u16 value);
u32 console_vcount_at(void);
void console_timer_wrote(const volatile u16 *at);
void console_wrote(const volatile void *where, u32 bytes);
void console_dma(u32 n, u32 src, u32 dest, u32 control);
void console_dma_own(u32 n, const void *src, u32 dest, u32 control);
void console_dma3(u32 src, u32 dest, u32 control);
void console_dma3_own(const void *src, u32 dest, u32 control);
void console_dma3_into(u32 src, void *dest, u32 control, u32 fetching);
void console_dma_stop(u32 n);
void console_vblank_dma3(void);
void console_store16(u32 at, u16 value);
u16 console_load16(u32 at);
u8 console_load8(u32 at);
void console_interrupt(u16 flags);

// for a program with an interrupt handler of its own
void console_intr_main(void);
void console_run_interrupt(void (*function)(void));
void console_intr_seen(u16 seen);
u16 console_intr_check(void);
void console_intr_checked(u16 value);

// the BIOS's two calls that start the console again, from the stub whose first is at `swi`, into the cartridge or, with
// `ram`, into the program in the work memory. It never comes back
void console_soft_reset(u32 swi, u32 flags, const struct console_program *ram, u32 r2, u32 r3);

// the cartridge's flash chip, 64 KB
u8 *console_flash(void);
u8 console_flash_read(const u8 *at);
void console_flash_write(u32 addr, u8 data);
#endif

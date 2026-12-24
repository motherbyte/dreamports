// The console's time, for the frames that end in the middle of the game's work, as power-on's do (kit/gba/c/clock.h,
// kit/gba/c/README.md, The console's time). After a twin's C does the work of a run of the original's instructions,
// it says which they were: TIME(from, to, next, ...), the run from `from` to `to` going on to `next`, odd in Thumb
// code, and after it, in order, where each of its loads and stores that isn't the pool's or the stack's reaches, and a
// mul's first register's value. Only the memory a load or store reaches decides its time, so most are named by it:
// IW the fast work memory, EW the slow one, ROM the cartridge, and a register by its own address, as the clock takes
// the game's writes of the DMA channels, the timers, the sound and WAITCNT at the stores of them. The console's
// compiler sees none of it.
#ifndef TIME_H
#define TIME_H

#define EW 0x02000000u
#define IW 0x03000000u
#define ROM 0x08000000u
#define FLASH 0x0E000000u
// DMA channel 3 started as the console's library starts it: where from, where to, how, and how read back
#define DMA3 0x040000D4u, 0x040000D8u, 0x040000DCu, 0x040000DCu

#ifdef MATCHING
#define TIME(from, to, next, ...)
#define TIME_MEMCPY(to, from, count)
#else
#include "clock.h"
// a run's `next` when it goes back from a call, to wherever the call came from, and an interrupt's function's when it
// goes back to the BIOS, which called it
#define BACK GBA_CLOCK_BACK
#define BIOS_BACK GBA_CLOCK_BIOS_BACK
#define TIME(from, to, next, ...)                                                                        \
  do {                                                                                                   \
    const uint32_t time_at_[] = { 0, ##__VA_ARGS__ };                                                    \
    gba_clock_run((from), (to), (next), time_at_ + 1, (int)(sizeof time_at_ / sizeof time_at_[0]) - 1); \
  } while (0)

// The compiler's memcpy, at 0x0809B2C4, between two whole-word addresses, each named by its memory: four words at a
// time, then one, then bytes; 15 bytes or fewer go a byte at a time from the start.
#define TIME_MEMCPY(to, from, count) time_memcpy((to), (from), (count))
static inline void time_memcpy(uint32_t to, uint32_t from, uint32_t count) {
  if (count <= 15) {
    TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  } else {
    TIME(0x0809B2C4, 0x0809B2DC, 0x0809B2DFu);
    while (count > 15) {
      count -= 16;
      TIME(0x0809B2DE, 0x0809B2F2, count > 15 ? 0x0809B2DFu : 0x0809B2F5u, from, to, from, to, from, to, from, to);
    }
    TIME(0x0809B2F4, 0x0809B2F6, count <= 3 ? 0x0809B303u : 0x0809B2F9u);
    while (count > 3) {
      count -= 4;
      TIME(0x0809B2F8, 0x0809B300, count > 3 ? 0x0809B2F9u : 0x0809B303u, from, to);
    }
    TIME(0x0809B302, 0x0809B302, 0x0809B305u);
  }
  TIME(0x0809B304, 0x0809B30C, count == 0 ? 0x0809B31Fu : 0x0809B30Fu);
  if (count > 0) {
    TIME(0x0809B30E, 0x0809B30E, 0x0809B311u);
    for (; count > 0; count--) {
      TIME(0x0809B310, 0x0809B31C, count > 1 ? 0x0809B311u : 0x0809B31Fu, from, to);
    }
  }
  TIME(0x0809B31E, 0x0809B320, BACK);
}
#endif
#endif

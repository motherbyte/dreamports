#ifndef SONIC_ADVANCE_TIME_MEMCPY_H
#define SONIC_ADVANCE_TIME_MEMCPY_H

#include "time.h"

// The compiler's memcpy, at 0x0809B2C4, between two whole-word addresses, each named by its memory: four words at a
// time, then one, then bytes; 15 bytes or fewer go a byte at a time from the start.
#ifdef MATCHING
#define TIME_MEMCPY(to, from, count)
#else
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

// The time the compiler's memset takes, 0x080979A4, to fill `size` bytes at a whole-word address: four words at a time,
// then one, then bytes.
#ifndef TIME_MEMSET_H
#define TIME_MEMSET_H
#include "time.h"

#ifdef MATCHING
#define TIME_MEMSET(at, size)
#else
#define TIME_MEMSET(at, size) time_memset((u32)(at), (size))
static inline void time_memset(u32 at, u32 size) {
  if (size <= 3) TIME(0x080979A4, 0x080979AE, 0x080979EB);
  else {
    TIME(0x080979A4, 0x080979AE, 0x080979B1);
    TIME(0x080979B0, 0x080979B6, 0x080979B9);
    TIME(0x080979B8, 0x080979C8, size <= 15 ? 0x080979DF : 0x080979CB);
    if (size > 15) {
      for (; size > 15; size -= 16) TIME(0x080979CA, 0x080979D6, size - 16 > 15 ? 0x080979CB : 0x080979D9, at, at, at, at);
      TIME(0x080979D8, 0x080979D8, 0x080979DF);
    }
    TIME(0x080979DE, 0x080979E0, size > 3 ? 0x080979DB : 0x080979E3);
    for (; size > 3; size -= 4) {
      TIME(0x080979DA, 0x080979DC, 0x080979DF, at);
      TIME(0x080979DE, 0x080979E0, size - 4 > 3 ? 0x080979DB : 0x080979E3);
    }
    TIME(0x080979E2, 0x080979E4, 0x080979EB);
  }
  TIME(0x080979EA, 0x080979F0, size != 0 ? 0x080979E7 : 0x080979F3);
  for (; size != 0; size--) {
    TIME(0x080979E6, 0x080979E8, 0x080979EB, at);
    TIME(0x080979EA, 0x080979F0, size > 1 ? 0x080979E7 : 0x080979F3);
  }
  TIME(0x080979F2, 0x080979F4, BACK);
}
#endif
#endif

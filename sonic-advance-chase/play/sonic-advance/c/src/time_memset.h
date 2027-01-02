#ifndef SONIC_ADVANCE_TIME_MEMSET_H
#define SONIC_ADVANCE_TIME_MEMSET_H

#include "time.h"

// The compiler's memset, at 0x0809B324, of a few bytes of the stack: under 16, as whole words first from an address
// that is one's start, then a byte at a time.
#ifdef MATCHING
#define TIME_MEMSET(aligned, count)
#else
#define TIME_MEMSET(aligned, count) time_memset((aligned), (count))
static inline void time_memset(int aligned, uint32_t count) {
  TIME(0x0809B324, 0x0809B32E, count <= 3 ? 0x0809B36Bu : 0x0809B331u);
  if (count > 3) {
    TIME(0x0809B330, 0x0809B336, aligned ? 0x0809B339u : 0x0809B36Bu);
    if (aligned) {
      TIME(0x0809B338, 0x0809B348, 0x0809B35Fu);
      TIME(0x0809B35E, 0x0809B360, 0x0809B35Bu);
      for (; count > 3; count -= 4) TIME(0x0809B35A, 0x0809B360, count > 7 ? 0x0809B35Bu : 0x0809B363u, IW);
      TIME(0x0809B362, 0x0809B364, 0x0809B36Bu);
    }
  }
  TIME(0x0809B36A, 0x0809B370, count ? 0x0809B367u : 0x0809B373u);
  for (; count; count--) TIME(0x0809B366, 0x0809B370, count > 1 ? 0x0809B367u : 0x0809B373u, IW);
  TIME(0x0809B372, 0x0809B374, BACK);
}
#endif
#endif

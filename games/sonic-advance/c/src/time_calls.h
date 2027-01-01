// The console's time for what the multiplayer rounds' functions share (time.h, time_walk.h): the library's calls of
// the BIOS, and two boxes looked at along one way.
#ifndef SONIC_ADVANCE_TIME_CALLS_H
#define SONIC_ADVANCE_TIME_CALLS_H

#include "time_walk.h"

#ifdef MATCHING
#define TIME_DIV(num, denom)
#define TIME_MOD(num, denom)
#define TIME_SQRT(num)
#define TIME_WALK_TO(stop, runs, at, conditions)
#else
#define TIME_DIV(num, denom)                                                                                          \
  do {                                                                                                               \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);     \
  } while (0)
#define TIME_MOD(num, denom)                                                                                          \
  do {                                                                                                               \
    if (gba_clock_swi(0x080997E8, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, BACK);     \
  } while (0)
#define TIME_SQRT(num)                                                                                                \
  do {                                                                                                               \
    if (gba_clock_swi(0x08099818, 8, (u32)(num), 0, 0, NULL) == 0) TIME(0x0809981A, 0x0809981A, BACK);                \
  } while (0)

// a walk up to the run at `stop`, which stops there each time, or none when it stands there already
#define TIME_WALK_TO(stop, runs, at, conditions)                                                                      \
  do {                                                                                                               \
    if ((at) != (stop)) TIME_WALK(runs, at, conditions);                                                              \
  } while (0)

// a box from `near0` to `far0` of `at0` against another along one way, as the original looks at them, in the four
// conditions from `first`: it starts after the other does, it reaches the other's start, it starts before the other,
// and the other ends before it starts
#define TIME_ALONG(first, at0, near0, far0, at1, near1, far1)                                                         \
  (TIME_IF(first, (at0) + (near0) > (at1) + (near1)) | TIME_IF((first) + 1, (at0) + (far0) >= (at1) + (near1))        \
   | TIME_IF((first) + 2, (at0) + (near0) < (at1) + (near1)) | TIME_IF((first) + 3, (at1) + (far1) < (at0) + (near0)))
#endif
#endif

#ifndef SONIC_ADVANCE_TIME_TOLD_H
#define SONIC_ADVANCE_TIME_TOLD_H

#include "time_walk.h"

// What a call answers, told to the clock as `told` by `walk`, before the code goes on with it, and of the call's own
// type: a distance can be below zero. The console's compiler sees only the call.
#ifdef MATCHING
#define TOLD(call, walk) (call)
#else
#define TOLD(call, walk)              \
  ({                                  \
    __typeof__(call) told = (call);   \
    walk;                             \
    told;                             \
  })
#endif
#endif

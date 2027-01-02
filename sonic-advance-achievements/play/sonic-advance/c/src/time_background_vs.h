// The console's time for a number's digits (background_vs.c): the runs of the original's instructions.
// time_walk.h says how they are read.
#ifndef SONIC_ADVANCE_TIME_BACKGROUND_VS_H
#define SONIC_ADVANCE_TIME_BACKGROUND_VS_H

#include "time_walk.h"

#ifndef MATCHING
// Base10DigitsToHexNibbles, 0x0800348C
enum { DIGITS_MORE = 1 };
static const struct TimeRun digitsRuns[] = {
  { 0x0800348C, 0x08003494, 0x08003496, 0, "" }, { 0x08003496, 0x0800349C, 0x080997E5, TIME_CALL, "." },
  { 0x0800349E, 0x080034C0, 0x08003496, DIGITS_MORE, "" }, { 0x080034C2, 0x080034C8, 0x00000000, TIME_LEAVE, "" },
};

#endif
#endif

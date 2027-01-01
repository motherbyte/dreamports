// The console's time for what a spring asks of a round's other players (spring.c): the runs of the original's
// instructions, each with the choice that takes it somewhere else. time_walk.h says how they are read.
#ifndef SONIC_ADVANCE_TIME_SPRING_H
#define SONIC_ADVANCE_TIME_SPRING_H

#include "time_walk.h"

#ifndef MATCHING
// sub_8022640, 0x08022610
enum { SPRING_ROUND_TEAM_RACE = 1, SPRING_ROUND_TEAM_HUNT, SPRING_ROUND_ANYONE, SPRING_ROUND_OWN,
  SPRING_ROUND_HOLDS, SPRING_ROUND_LAST, SPRING_ROUND_ANOTHER };
static const struct TimeRun springRoundRuns[] = {
  { 0x08022610, 0x08022662, 0x0802266A, SPRING_ROUND_TEAM_RACE, "IIEIIIIII" },
  { 0x08022664, 0x08022668, 0x080226B2, -SPRING_ROUND_TEAM_HUNT, "I" },
  { 0x0802266A, 0x08022674, 0x080226B2, -SPRING_ROUND_ANYONE, "II" }, { 0x08022676, 0x08022676, 0x08022678, 0, "" },
  { 0x08022678, 0x08022682, 0x0802269E, SPRING_ROUND_OWN, "^S" },
  { 0x08022684, 0x0802269A, 0x0802269E, -SPRING_ROUND_HOLDS, "III" }, { 0x0802269C, 0x0802269C, 0x0802269E, 0, "" },
  { 0x0802269E, 0x080226A6, 0x080226B2, SPRING_ROUND_LAST, "" },
  { 0x080226A8, 0x080226B0, 0x08022678, SPRING_ROUND_ANOTHER, "I" },
};

#endif
#endif

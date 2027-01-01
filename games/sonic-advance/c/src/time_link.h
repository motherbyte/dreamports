#ifndef SONIC_ADVANCE_TIME_LINK_H
#define SONIC_ADVANCE_TIME_LINK_H

#include "time.h"

// The console's time for the look a linked game's screens have at who still answers, which is the same instructions in
// each of them: from `first`, when a game is linked, a turn for each console of the game, whose part for a console that
// was heard is at `heard` and whose last run ends at `last`, and on to `after`. It is told before the look itself, and
// only up to a console given up. Where the first run is shorter than the others', TIME_LINK_TO names its end too, and
// TIME_LINK_BY the jump at `by` that a turn with no console after it takes on its way to `after`.
#ifdef MATCHING
#define TIME_LINK(first, heard, last, after)
#define TIME_LINK_TO(first, firstTo, heard, last, after)
#define TIME_LINK_BY(first, heard, last, by, after)
#else
extern u8 gMultiplayerConnections;
#define TIME_LINK(first, heard, last, after) time_link((first), (first) + 0xE, (heard), (last), (after), 0)
#define TIME_LINK_BY(first, heard, last, by, after) time_link((first), (first) + 0xE, (heard), (last), (after), (by))
#define TIME_LINK_TO(first, firstTo, heard, last, after) time_link((first), (firstTo), (heard), (last), (after), 0)
static inline void time_link(u32 first, u32 firstTo, u32 heard, u32 last, u32 after, u32 by) {
  u32 turn = firstTo + 6, id = 0;

  TIME(first, firstTo, (gMultiplayerConnections & 1) ? firstTo + 3 : after | 1, IW);
  if (!(gMultiplayerConnections & 1)) return;
  TIME(firstTo + 2, firstTo + 4, turn | 1);
  for (;;) {
    if (gMultiSioStatusFlags & (1u << id)) {
      TIME(turn, turn + 0xC, heard | 1, IW);
      TIME(heard, heard + 2, heard + 5, IW);
    } else {
      TIME(turn, turn + 0xC, turn + 0xF, IW);
      if (gMultiplayerMissingHeartbeats[id] > 180) {
        TIME(turn + 0xE, turn + 0x1A, turn + 0x1D, IW, IW);
        return;
      }
      TIME(turn + 0xE, turn + 0x1A, heard + 5, IW, IW);
    }
    id++;
    TIME(heard + 4, heard + 0xA, id >= 4 ? after | 1 : heard + 0xD);
    if (id >= 4) return;
    TIME(heard + 0xC, last, ((gMultiplayerConnections >> id) & 1) ? turn | 1 : (by ? by : after) | 1, IW);
    if (!((gMultiplayerConnections >> id) & 1)) break;
  }
  if (by) TIME(by, by, after | 1);
}
#endif
#endif

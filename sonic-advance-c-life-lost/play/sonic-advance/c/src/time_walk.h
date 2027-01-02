#ifndef SONIC_ADVANCE_TIME_WALK_H
#define SONIC_ADVANCE_TIME_WALK_H

#include "time.h"

// The console's time for a function with many short runs, as one that looks at the player and the partner in turn has:
// its runs are in a table, and its C says only what each choice came to. TIME_WALK goes from one run to the next until
// a call, whose own C then runs, or a loop's next turn, or the end of the function.
#ifdef MATCHING
#define TIME_WALK_FROM(at, from)
#define TIME_WALK(runs, at, conditions, ...)
#else
/** A run, from `from` to `to`, whose last instruction goes to `taken`: always, when `on` is 0, or when condition `on` is
 *  so, or, below 0, when it isn't, and on to the next instruction otherwise. `reads` is where each of its loads and
 *  stores reaches, a letter each: I the fast work memory, E the slow one, R the cartridge, S SIOCNT, and V the next of
 *  the values given, a multiplication's. A run that starts a loop's turn has ^ before them, where the
 *  walk stops as it goes back to it, or . where it stops each time. */
struct TimeRun {
  u32 from, to, taken;
  s32 on;
  const char *reads;
};
// a run that calls `taken`, and one that goes back from the function
#define TIME_CALL 0x100
#define TIME_LEAVE 0x101
// the conditions many functions have, above the ones a function names for itself: the player rather than the partner,
// another turn of the loop, and a place too far from the camera, right, left, down and up, or off the screen, across,
// up and down
enum {
  TIME_FIRST = 22,
  TIME_MORE,
  TIME_FAR_RIGHT,
  TIME_FAR_LEFT,
  TIME_FAR_DOWN,
  TIME_FAR_UP,
  TIME_OFF_ACROSS,
  TIME_OFF_UP,
  TIME_OFF_DOWN
};
#define TIME_PLACE(worldX, worldY, screenX, screenY)                                      \
  (TIME_IF(TIME_FAR_RIGHT, (worldX) > gStageCamera.x + 368)                               \
   | TIME_IF(TIME_FAR_LEFT, (worldX) < gStageCamera.x - 128)                              \
   | TIME_IF(TIME_FAR_DOWN, (worldY) > gStageCamera.y + 288)                              \
   | TIME_IF(TIME_FAR_UP, (worldY) < gStageCamera.y - 128)                                \
   | TIME_IF(TIME_OFF_ACROSS, (u16)((screenX) + 128) > 240 + 256)                         \
   | TIME_IF(TIME_OFF_UP, (screenY) + 128 < 0) | TIME_IF(TIME_OFF_DOWN, (screenY) > 160 + 128))
// a condition as a bit
#define TIME_IF(condition, value) ((value) ? 1u << (condition) : 0u)

// where the function's walk stands
#define TIME_WALK_FROM(at, from) u32 at = (from)
#define TIME_WALK(runs, at, conditions, ...)                                                                     \
  do {                                                                                                           \
    const uint32_t time_values_[] = { 0, ##__VA_ARGS__ };                                                        \
    (at) = time_walk((runs), (int)(sizeof(runs) / sizeof((runs)[0])), (at), (conditions), time_values_ + 1);     \
  } while (0)

static const struct TimeRun *time_walk_find(const struct TimeRun *runs, int count, u32 at) {
  int low = 0, high = count - 1;

  while (low <= high) {
    int middle = (low + high) / 2;

    if (runs[middle].from == at) return &runs[middle];
    if (runs[middle].from < at) low = middle + 1;
    else high = middle - 1;
  }
  return NULL;
}

static u32 time_walk(const struct TimeRun *runs, int count, u32 at, u32 conditions, const uint32_t *values) {
  const struct TimeRun *run;

  while ((run = time_walk_find(runs, count, at)) != NULL) {
    const char *kind = run->reads;
    uint32_t reads[32];
    int n = 0;

    if (*kind == '^' || *kind == '.') kind++;
    for (; *kind != '\0'; kind++) {
      reads[n++] = *kind == 'I' ? IW : *kind == 'E' ? EW : *kind == 'R' ? ROM : *kind == 'S' ? 0x04000128u : *values++;
    }
    if (run->on == TIME_LEAVE) {
      gba_clock_run(run->from, run->to, BACK, reads, n);
      return 0;
    }
    if (run->on == TIME_CALL) {
      gba_clock_run(run->from, run->to, run->taken, reads, n);
      return run->to + 2;
    }
    at = run->on == 0 || (run->on < 0 ? !(conditions >> -run->on & 1) : (int)(conditions >> run->on & 1)) ? run->taken
                                                                                                         : run->to + 2;
    gba_clock_run(run->from, run->to, at | 1, reads, n);
    {
      const struct TimeRun *next = time_walk_find(runs, count, at);

      if (next != NULL && (next->reads[0] == '.' || (next->reads[0] == '^' && next <= run))) return at;
    }
  }
  return at;
}
#endif
#endif

#ifndef SONIC_ADVANCE_TIME_OBJECTS_H
#define SONIC_ADVANCE_TIME_OBJECTS_H

#include "time.h"

// The console's time for what the stage's objects have in common, whose instructions are the same but for where they
// are and how long a run is. The console's compiler sees none of it.
#ifdef MATCHING
#define TIME_EITHER(i, from, to, partner, partnerTo, player, playerTo, next, ...)
#define TIME_PICK(i, from, to, ...)
#define TIME_RANGE(x, y, second, secondTo, secondReads, third, thirdTo, thirdReads, off, on)
#define TIME_BOXES(at, across, down, miss, x0, y0, b0, x1, y1, b1)
#define TIME_DIV(num, denom)
#define TIME_MOD(num, denom)
#else
// a choice between the partner and the player, from `from` to `to`, then the run that reaches the one it is, both
// going on to `next`
#define TIME_EITHER(i, from, to, partner, partnerTo, player, playerTo, next, ...)      \
  do {                                                                                 \
    TIME((from), (to), ((i) == 0 ? (player) : (partner)) + 1);                         \
    if ((i) == 0) TIME((player), (playerTo), (next), ##__VA_ARGS__);                   \
    else TIME((partner), (partnerTo), (next), ##__VA_ARGS__);                          \
  } while (0)
// the same choice where only the partner takes one instruction more
#define TIME_PICK(i, from, to, ...)                                                    \
  do {                                                                                 \
    TIME((from), (to), (i) == 0 ? (to) + 5 : (to) + 3, ##__VA_ARGS__);                 \
    if ((i) != 0) TIME((to) + 2, (to) + 2, (to) + 5);                                  \
  } while (0)
// whether a place is off the screen, after the run that looks across it: up, then down, each with as many reads of
// the fast work memory as it has, going on to `off` or to `on`
#define TIME_RANGE(x, y, second, secondTo, secondReads, third, thirdTo, thirdReads, off, on)                   \
  time_range((x), (y), (second), (secondTo), (secondReads), (third), (thirdTo), (thirdReads), (off), (on))
static inline int time_off_across(s32 x) { return (u16)(x + 128) > 240 + 256; }
static inline void time_range(s32 x, s32 y, u32 second, u32 secondTo, int secondReads, u32 third, u32 thirdTo,
                              int thirdReads, u32 off, u32 on) {
  static const uint32_t reads[] = { IW, IW, IW };

  if (time_off_across(x)) return;
  gba_clock_run(second, secondTo, y + 128 < 0 ? off : third + 1, reads, secondReads);
  if (y + 128 >= 0) gba_clock_run(third, thirdTo, y > 160 + 128 ? off : on, reads, thirdReads);
}
// whether two boxes touch, from `at`: across and then down, each its first side against the other's, the run that
// reads them ending `across` and `down` after its start, going on to `miss` or to the code past it all
#define TIME_BOXES(at, across, down, miss, x0, y0, b0, x1, y1, b1)                                               \
  time_boxes((at), (across), (down), (miss), (x0) + (b0).left, (x0) + (b0).right, (y0) + (b0).top,               \
             (y0) + (b0).bottom, (x1) + (b1).left, (x1) + (b1).right, (y1) + (b1).top, (y1) + (b1).bottom)
// one way: `from` and `to` are the first box's sides, and `otherFrom` and `otherTo` the second's
static inline int time_boxes_way(u32 at, u32 first, u32 miss, s32 from, s32 to, s32 otherFrom, s32 otherTo) {
  u32 next = at + first + 2;

  TIME(at, at + first, from > otherFrom ? next + 0x17 : next + 1, IW, IW, IW);
  if (from <= otherFrom) {
    TIME(next, next + 0x10, to >= otherFrom ? next + 0x29 : next + 0x13, IW);
    if (to >= otherFrom) return 1;
    TIME(next + 0x12, next + 0x14, from < otherFrom ? miss : next + 0x17);
    if (from < otherFrom) return 0;
  }
  TIME(next + 0x16, next + 0x26, otherTo < from ? miss : next + 0x29, IW);
  return otherTo >= from;
}
static inline void time_boxes(u32 at, u32 across, u32 down, u32 miss, s32 left, s32 right, s32 top, s32 bottom,
                              s32 otherLeft, s32 otherRight, s32 otherTop, s32 otherBottom) {
  if (time_boxes_way(at, across, miss, left, right, otherLeft, otherRight))
    time_boxes_way(at + across + 0x2A, down, miss, top, bottom, otherTop, otherBottom);
}
// one way of two boxes touching where the compiler laid it out its own way: whether the first's `from` is past the
// second's, from `at` to `atTo` with `reads`, then whether its `to` reaches it, the way out when its `from` is short of
// it, and whether the second's `to` reaches the first, each named by where it runs; a way out that a branch of its own
// takes names that branch, 0 when there's none. It gives back whether they touch.
struct TimeWay {
  u32 at, atTo, reads, reach, reachTo, reachReads, out, outTo, outHop, other, otherTo, otherReads, otherHop, on, miss;
};
static inline int time_way(const struct TimeWay *w, s32 from, s32 to, s32 otherFrom, s32 otherTo) {
  static const uint32_t reads[] = { IW, IW, IW, IW, IW, IW, IW, IW };

  gba_clock_run(w->at, w->atTo, (from > otherFrom ? w->other : w->reach) + 1, reads, w->reads);
  if (from <= otherFrom) {
    gba_clock_run(w->reach, w->reachTo, (to >= otherFrom ? w->on : w->out) + 1, reads, w->reachReads);
    if (to >= otherFrom) return 1;
    TIME(w->out, w->outTo, (from < otherFrom ? (w->outHop ? w->outHop : w->miss) : w->other) + 1);
    if (from < otherFrom) {
      if (w->outHop) TIME(w->outHop, w->outHop, w->miss + 1);
      return 0;
    }
  }
  gba_clock_run(w->other, w->otherTo, (otherTo < from ? (w->otherHop ? w->otherHop : w->miss) : w->on) + 1, reads,
                w->otherReads);
  if (otherTo < from && w->otherHop) TIME(w->otherHop, w->otherHop, w->miss + 1);
  return otherTo >= from;
}
// a remainder by the BIOS's stub at 0x080997E8, its swi and its way back
#define TIME_MOD(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E8, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, BACK); \
  } while (0)
// a division by the BIOS's stub at 0x080997E4, its swi and its way back
#define TIME_DIV(num, denom)                                                                                  \
  do {                                                                                                        \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif
#endif

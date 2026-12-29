/*
 * Moments of a visit the Dreamports native launcher keeps so a game that stopped can go back to one: the game's whole
 * state copied every few seconds (module.h, dp_module_state), with every frame's input since the oldest, so the game
 * is put back at a kept moment and played on, unseen, to the very frame asked for. A moment keeps only the pages of
 * memory that changed since the one before, and all of them together stay under a limit of bytes, the oldest going
 * first. Pure C11, with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_REWIND_H
#define DREAMPORTS_LAUNCHER_REWIND_H

#include "module.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** How many moments are kept at most, how far apart in seconds, and the parts of state a module may give. */
#define DP_REWIND_MOST_POINTS 61
#define DP_REWIND_EVERY_SECONDS 5
#define DP_REWIND_MOST_PARTS 4
#define DP_REWIND_PAGE 4096u
/** The most memory all kept moments may take together unless dp_rewind_init is told another. */
#define DP_REWIND_DEFAULT_BYTES (256u * 1024u * 1024u)

/** How long ago a player may ask to go back to, in seconds, shortest first. */
#define DP_REWIND_CHOICES 5
extern const int dp_rewind_choice_seconds[DP_REWIND_CHOICES];

typedef struct dp_rewind_slab dp_rewind_slab;

typedef struct dp_rewind_point {
  uint64_t frame;
  uint64_t part_size[DP_REWIND_MOST_PARTS];
  uint32_t *pages[DP_REWIND_MOST_PARTS];
  int part_count;
} dp_rewind_point;

typedef struct dp_rewind {
  dp_rewind_point points[DP_REWIND_MOST_POINTS];
  int point_count;
  uint64_t bytes_held;
  uint64_t bytes_most;
  /* frames played so far, how many make a second, and how many pass between two kept moments */
  uint64_t frames;
  double frames_per_second;
  uint32_t every_frames;
  /* the frame the next moment is due at, whether or not the last one could be kept */
  uint64_t next_due;
  /* the input of each of the last `input_room` frames, frame f at f % input_room */
  dp_input *inputs;
  uint32_t input_room;
  /* pooled 4 KB-aligned page slabs with parallel refcount arrays */
  dp_rewind_slab *slabs;
  uint32_t slab_count;
  uint32_t slab_cap;
  uint32_t alloc_slab_hint;
  int too_large;
} dp_rewind;

/** Starts keeping nothing, for a game of `frames_per_second`, under `bytes_most` bytes (0 for the default). Returns 1,
 *  or 0 when there is no memory for the inputs, after which nothing is ever kept. */
int dp_rewind_init(dp_rewind *rw, double frames_per_second, uint64_t bytes_most);

/** Lets go of every kept moment and the inputs. */
void dp_rewind_free(dp_rewind *rw);

/** Whether a moment is due before the next frame is played: none was tried yet, or `every_frames` have passed since. */
int dp_rewind_due(const dp_rewind *rw);

/**
 * Keeps the state in `parts` as the moment before the next frame. A moment that can't be kept, for want of memory or
 * because it alone is over the limit, is left out, and those before it stay. Returns 1 when it was kept.
 */
int dp_rewind_keep(dp_rewind *rw, const dp_state_part *parts, int part_count);

/** Notes the input the next frame is played with, and counts the frame. */
void dp_rewind_played(dp_rewind *rw, const dp_input *input);

/** Whether the visit has a kept moment at least `seconds` before now. */
int dp_rewind_can(const dp_rewind *rw, int seconds);

/**
 * Goes back to `seconds` before now: writes the newest moment kept at or before that frame over `parts` (the module's
 * parts as they are now), zeros after a part that was shorter then, and forgets the moments after it. `*out_replay` is
 * how many frames the caller must then play, with dp_rewind_replay_input() and dp_rewind_played() for each, to reach
 * the frame asked for. Returns 1, or 0 with nothing written when there is no such moment or the parts don't fit.
 */
int dp_rewind_back(dp_rewind *rw, int seconds, const dp_state_part *parts, int part_count, uint32_t *out_replay);

/** The input the next frame was played with the first time, while frames are played again after dp_rewind_back(). */
const dp_input *dp_rewind_replay_input(const dp_rewind *rw);

#ifdef __cplusplus
}
#endif

#endif

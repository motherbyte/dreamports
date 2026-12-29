/* Unit tests for the launcher's kept moments (rewind.c) and the report recorder forgetting frames (report.c). */

#include "rewind.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg) {
  fprintf(stderr, "test_rewind failed: %s\n", msg);
  return 1;
}

/* a made-up game: its values, and a memory whose first word counts the frames and whose page `frame % 8` is marked */
typedef struct toy {
  uint32_t values[8];
  uint8_t *memory;
  uint64_t size;
} toy;

static void toy_step(toy *t, const dp_input *in) {
  uint32_t frame;
  memcpy(&frame, t->memory, 4);
  frame++;
  memcpy(t->memory, &frame, 4);
  t->values[0] = frame;
  t->values[1] += in->buttons;
  t->memory[DP_REWIND_PAGE * (1u + frame % 8u) + 7u] = (uint8_t)frame;
}

static int toy_parts(toy *t, dp_state_part *parts) {
  parts[0].bytes = (uint8_t *)t->values;
  parts[0].size = sizeof t->values;
  parts[1].bytes = t->memory;
  parts[1].size = t->size;
  return 2;
}

int main(void) {
  dp_rewind *rw = (dp_rewind *)malloc(sizeof *rw);
  toy t, twin;
  memset(&t, 0, sizeof t);
  memset(&twin, 0, sizeof twin);
  /* 64 pages and a bit, so the last page is a short one */
  t.size = twin.size = 64u * DP_REWIND_PAGE + 100u;
  t.memory = (uint8_t *)calloc(1u, (size_t)t.size + DP_REWIND_PAGE * 4u);
  twin.memory = (uint8_t *)calloc(1u, (size_t)twin.size + DP_REWIND_PAGE * 4u);
  if (!rw || !t.memory || !twin.memory) return fail("out of memory");

  if (!dp_rewind_init(rw, 60.0, 0u)) return fail("init");
  if (rw->every_frames != 300u) return fail("a moment every 5 seconds is every 300 frames at 60 a second");
  if (dp_rewind_can(rw, 10)) return fail("nothing to go back to before anything is played");

  /* 1000 frames, a moment kept whenever one is due, and a twin that is only played to frame 400 */
  dp_state_part parts[DP_REWIND_MOST_PARTS];
  uint64_t after_first = 0u;
  for (uint32_t f = 0u; f < 1000u; f++) {
    dp_input in;
    memset(&in, 0, sizeof in);
    in.buttons = (f * 7u) & 0xFFu;
    if (dp_rewind_due(rw)) {
      if (!dp_rewind_keep(rw, parts, toy_parts(&t, parts))) return fail("keep");
      if (rw->point_count == 1) after_first = rw->bytes_held;
    }
    toy_step(&t, &in);
    if (f < 400u) toy_step(&twin, &in);
    dp_rewind_played(rw, &in);
  }
  if (rw->point_count != 4) return fail("expected moments at frames 0, 300, 600 and 900");
  /* each later moment holds only the pages that changed: the counter's, eight marked ones, and its own lists */
  if (rw->bytes_held - after_first > 3u * 12u * (uint64_t)(DP_REWIND_PAGE + 64u)) {
    return fail("moments after the first should keep only the pages that changed");
  }
  if (!dp_rewind_can(rw, 10) || dp_rewind_can(rw, 30)) return fail("1000 frames reach 10 seconds back and not 30");

  /* the memory grows after the moments were kept, as a game's may, and what is past the old end is zeroed */
  t.size += DP_REWIND_PAGE * 2u;
  memset(t.memory + t.size - DP_REWIND_PAGE * 2u, 0xAB, DP_REWIND_PAGE * 2u);

  /* 10 seconds back from frame 1000 is frame 400: the moment at 300, then 100 frames played again */
  uint32_t replay = 0u;
  if (!dp_rewind_back(rw, 10, parts, toy_parts(&t, parts), &replay)) return fail("back");
  if (replay != 100u || rw->frames != 300u || rw->point_count != 2) return fail("expected the moment at 300 and 100 frames to play again");
  for (uint32_t i = 0u; i < replay; i++) {
    dp_input in = *dp_rewind_replay_input(rw);
    if (in.buttons != ((299u + i + 1u) * 7u & 0xFFu)) return fail("the inputs played again should be the ones played the first time");
    toy_step(&t, &in);
    dp_rewind_played(rw, &in);
  }
  if (memcmp(t.values, twin.values, sizeof t.values) != 0) return fail("values differ from a game only played to frame 400");
  if (memcmp(t.memory, twin.memory, (size_t)twin.size) != 0) return fail("memory differs from a game only played to frame 400");
  for (uint64_t i = twin.size; i < t.size; i++) {
    if (t.memory[i] != 0u) return fail("memory past the old end should be zeros");
  }
  if (dp_rewind_can(rw, 10)) return fail("400 frames don't reach 10 seconds back");

  /* parts that no longer fit are refused, and nothing is written */
  for (uint32_t f = 0u; f < 700u; f++) {
    dp_input in;
    memset(&in, 0, sizeof in);
    if (dp_rewind_due(rw)) (void)dp_rewind_keep(rw, parts, toy_parts(&t, parts));
    toy_step(&t, &in);
    dp_rewind_played(rw, &in);
  }
  uint32_t before = t.values[0];
  toy_parts(&t, parts);
  parts[1].size = 8u;
  if (dp_rewind_back(rw, 10, parts, 2, &replay) || t.values[0] != before) return fail("a memory shorter than the moment's should be refused");
  dp_rewind_free(rw);

  /* a limit of bytes: the oldest moments go first, and a moment over it alone is never kept */
  if (!dp_rewind_init(rw, 60.0, 80u * DP_REWIND_PAGE)) return fail("init with a limit");
  t.size = 64u * DP_REWIND_PAGE;
  for (uint32_t f = 0u; f < 3000u; f++) {
    dp_input in;
    memset(&in, 0, sizeof in);
    if (dp_rewind_due(rw)) {
      /* every page changes, so no two moments share any */
      memset(t.memory, (int)(f / 300u + 1u), (size_t)t.size);
      (void)dp_rewind_keep(rw, parts, toy_parts(&t, parts));
    }
    dp_rewind_played(rw, &in);
    if (rw->bytes_held > 80u * DP_REWIND_PAGE) return fail("kept moments went over the limit");
  }
  if (rw->point_count != 1 || rw->points[0].frame != 2700u) return fail("only the newest moment should fit under the limit");
  dp_rewind_free(rw);
  if (!dp_rewind_init(rw, 60.0, 8u * DP_REWIND_PAGE)) return fail("init with a small limit");
  if (dp_rewind_keep(rw, parts, toy_parts(&t, parts)) || rw->point_count != 0 || rw->bytes_held != 0u) {
    return fail("a moment over the limit alone should not be kept");
  }
  if (rw->slab_count != 0u) return fail("oversize snapshot should short-circuit before allocating any slabs");
  if (dp_rewind_due(rw)) return fail("a moment that couldn't be kept should not be tried again the next frame");
  /* Advancing another 5 seconds should stay short-circuited instead of wasting CPU repeatedly */
  for (uint32_t f = 0u; f < 400u; f++) dp_rewind_played(rw, NULL);
  if (dp_rewind_due(rw)) return fail("oversize snapshot should stay disabled on future 5-second boundaries");
  dp_rewind_free(rw);

  /* more than the most moments: the oldest goes, and 5 minutes back is still reached */
  if (!dp_rewind_init(rw, 60.0, 0u)) return fail("init for a long visit");
  t.size = 4u * DP_REWIND_PAGE;
  for (uint32_t f = 0u; f < 30000u; f++) {
    dp_input in;
    memset(&in, 0, sizeof in);
    if (dp_rewind_due(rw)) (void)dp_rewind_keep(rw, parts, toy_parts(&t, parts));
    dp_rewind_played(rw, &in);
  }
  if (rw->point_count != DP_REWIND_MOST_POINTS) return fail("expected the most moments kept after a long visit");
  for (int c = 0; c < DP_REWIND_CHOICES; c++) {
    if (!dp_rewind_can(rw, dp_rewind_choice_seconds[c])) return fail("a long visit should reach every choice");
  }
  dp_rewind_free(rw);

  free(t.memory);
  free(twin.memory);
  free(rw);
  printf("test_rewind ok\n");
  return 0;
}

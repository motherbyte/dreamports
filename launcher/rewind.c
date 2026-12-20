/*
 * Kept moments of a visit for the Dreamports native launcher (rewind.h).
 *
 * SPDX-License-Identifier: MIT
 */

#include "rewind.h"

#include <stdlib.h>
#include <string.h>

const int dp_rewind_choice_seconds[DP_REWIND_CHOICES] = { 10, 30, 60, 120, 300 };

/* one page of a part as it was, shared by every moment in a row that found it unchanged */
struct dp_rewind_page {
  uint32_t refs;
  uint8_t bytes[DP_REWIND_PAGE];
};

static uint64_t pages_of(uint64_t size) { return (size + DP_REWIND_PAGE - 1u) / DP_REWIND_PAGE; }

static void drop_page(dp_rewind *rw, dp_rewind_page *page) {
  if (!page || --page->refs > 0u) return;
  rw->bytes_held -= sizeof *page;
  free(page);
}

static void drop_point(dp_rewind *rw, dp_rewind_point *point) {
  for (int p = 0; p < point->part_count; p++) {
    uint64_t count = pages_of(point->part_size[p]);
    if (point->pages[p]) {
      for (uint64_t i = 0; i < count; i++) drop_page(rw, point->pages[p][i]);
      rw->bytes_held -= count * sizeof(dp_rewind_page *);
      free(point->pages[p]);
    }
  }
  memset(point, 0, sizeof *point);
}

static void drop_oldest(dp_rewind *rw) {
  if (rw->point_count <= 0) return;
  drop_point(rw, &rw->points[0]);
  memmove(&rw->points[0], &rw->points[1], (size_t)(rw->point_count - 1) * sizeof rw->points[0]);
  rw->point_count--;
  memset(&rw->points[rw->point_count], 0, sizeof rw->points[0]);
}

int dp_rewind_init(dp_rewind *rw, double frames_per_second, uint64_t bytes_most) {
  memset(rw, 0, sizeof *rw);
  if (!(frames_per_second >= 1.0) || frames_per_second > 1000.0) frames_per_second = 60.0;
  rw->frames_per_second = frames_per_second;
  rw->every_frames = (uint32_t)(frames_per_second * DP_REWIND_EVERY_SECONDS + 0.5);
  if (rw->every_frames < 1u) rw->every_frames = 1u;
  rw->bytes_most = bytes_most ? bytes_most : DP_REWIND_DEFAULT_BYTES;
  /* every frame between the oldest moment there can be and now */
  rw->input_room = rw->every_frames * (uint32_t)(DP_REWIND_MOST_POINTS + 1);
  rw->inputs = (dp_input *)calloc(rw->input_room, sizeof *rw->inputs);
  if (!rw->inputs) {
    rw->input_room = 0u;
    return 0;
  }
  return 1;
}

void dp_rewind_free(dp_rewind *rw) {
  if (!rw) return;
  while (rw->point_count > 0) drop_oldest(rw);
  free(rw->inputs);
  memset(rw, 0, sizeof *rw);
}

int dp_rewind_due(const dp_rewind *rw) {
  return rw->inputs && rw->frames >= rw->next_due;
}

int dp_rewind_keep(dp_rewind *rw, const dp_state_part *parts, int part_count) {
  if (!rw->inputs || !parts || part_count <= 0 || part_count > DP_REWIND_MOST_PARTS) return 0;
  rw->next_due = rw->frames + rw->every_frames;
  if (rw->point_count == DP_REWIND_MOST_POINTS) drop_oldest(rw);

  const dp_rewind_point *before = rw->point_count > 0 ? &rw->points[rw->point_count - 1] : NULL;
  dp_rewind_point *point = &rw->points[rw->point_count];
  memset(point, 0, sizeof *point);
  point->frame = rw->frames;
  point->part_count = part_count;
  int ok = 1;
  for (int p = 0; p < part_count && ok; p++) {
    uint64_t size = parts[p].size, count = pages_of(size);
    point->part_size[p] = size;
    if (!count) continue;
    if (!parts[p].bytes || count > SIZE_MAX / sizeof(dp_rewind_page *)) {
      point->part_size[p] = 0u;
      ok = 0;
      break;
    }
    point->pages[p] = (dp_rewind_page **)calloc((size_t)count, sizeof(dp_rewind_page *));
    if (!point->pages[p]) {
      point->part_size[p] = 0u;
      ok = 0;
      break;
    }
    rw->bytes_held += count * sizeof(dp_rewind_page *);
    uint64_t before_count = (before && p < before->part_count) ? pages_of(before->part_size[p]) : 0u;
    for (uint64_t i = 0; i < count; i++) {
      const uint8_t *now = parts[p].bytes + i * DP_REWIND_PAGE;
      size_t length = (i + 1u == count && size % DP_REWIND_PAGE) ? (size_t)(size % DP_REWIND_PAGE) : DP_REWIND_PAGE;
      dp_rewind_page *same = i < before_count ? before->pages[p][i] : NULL;
      /* a last page shorter than a whole one is zeros after its end, in the copy as in what it is compared with */
      if (same && memcmp(same->bytes, now, length) == 0 &&
          (length == DP_REWIND_PAGE || i + 1u == before_count)) {
        same->refs++;
        point->pages[p][i] = same;
        continue;
      }
      dp_rewind_page *page = (dp_rewind_page *)malloc(sizeof *page);
      if (!page) {
        ok = 0;
        break;
      }
      page->refs = 1u;
      memcpy(page->bytes, now, length);
      if (length < DP_REWIND_PAGE) memset(page->bytes + length, 0, DP_REWIND_PAGE - length);
      point->pages[p][i] = page;
      rw->bytes_held += sizeof *page;
    }
  }
  if (!ok) {
    drop_point(rw, point);
    return 0;
  }
  rw->point_count++;
  /* under the limit again, by the oldest; a moment that is over it alone isn't kept */
  while (rw->bytes_held > rw->bytes_most && rw->point_count > 1) drop_oldest(rw);
  if (rw->bytes_held > rw->bytes_most) {
    drop_oldest(rw);
    return 0;
  }
  return 1;
}

void dp_rewind_played(dp_rewind *rw, const dp_input *input) {
  if (rw->inputs) {
    dp_input *slot = &rw->inputs[rw->frames % rw->input_room];
    if (input) {
      if (slot != input) *slot = *input;
    } else {
      memset(slot, 0, sizeof *slot);
    }
  }
  rw->frames++;
}

/* the newest moment at or before `seconds` ago, or -1 */
static int point_for(const dp_rewind *rw, int seconds, uint64_t *out_target) {
  if (!rw->inputs || seconds <= 0) return -1;
  uint64_t back = (uint64_t)((double)seconds * rw->frames_per_second + 0.5);
  if (back == 0u || back > rw->frames) return -1;
  uint64_t target = rw->frames - back;
  for (int i = rw->point_count - 1; i >= 0; i--) {
    if (rw->points[i].frame > target) continue;
    /* every input from there to the frame asked for is still kept */
    if (rw->frames - rw->points[i].frame > rw->input_room) return -1;
    if (out_target) *out_target = target;
    return i;
  }
  return -1;
}

int dp_rewind_can(const dp_rewind *rw, int seconds) { return point_for(rw, seconds, NULL) >= 0; }

int dp_rewind_back(dp_rewind *rw, int seconds, const dp_state_part *parts, int part_count, uint32_t *out_replay) {
  uint64_t target = 0u;
  int at = point_for(rw, seconds, &target);
  if (at < 0 || !parts) return 0;
  const dp_rewind_point *point = &rw->points[at];
  if (part_count != point->part_count) return 0;
  for (int p = 0; p < part_count; p++) {
    if (parts[p].size < point->part_size[p] || (parts[p].size && !parts[p].bytes)) return 0;
  }
  for (int p = 0; p < part_count; p++) {
    uint64_t size = point->part_size[p], count = pages_of(size);
    for (uint64_t i = 0; i < count; i++) {
      size_t length = (i + 1u == count && size % DP_REWIND_PAGE) ? (size_t)(size % DP_REWIND_PAGE) : DP_REWIND_PAGE;
      memcpy(parts[p].bytes + i * DP_REWIND_PAGE, point->pages[p][i]->bytes, length);
    }
    if (parts[p].size > size) memset(parts[p].bytes + size, 0, (size_t)(parts[p].size - size));
  }
  while (rw->point_count > at + 1) {
    drop_point(rw, &rw->points[rw->point_count - 1]);
    rw->point_count--;
  }
  rw->frames = point->frame;
  rw->next_due = point->frame + rw->every_frames;
  if (out_replay) *out_replay = (uint32_t)(target - point->frame);
  return 1;
}

const dp_input *dp_rewind_replay_input(const dp_rewind *rw) {
  return rw->inputs ? &rw->inputs[rw->frames % rw->input_room] : NULL;
}

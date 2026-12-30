/*
 * Kept moments of a visit for the Dreamports native launcher (rewind.h).
 * Uses pooled 4 KB-aligned page slabs and parallel refcount arrays so snapshots
 * avoid per-page malloc/free overhead and heap fragmentation.
 *
 * SPDX-License-Identifier: MIT
 */

#include "rewind.h"

#include <stdlib.h>
#include <string.h>

const int dp_rewind_choice_seconds[DP_REWIND_CHOICES] = { 10, 30, 60, 120, 300 };

#define DP_REWIND_SLAB_PAGES 256u
#define DP_REWIND_NO_PAGE UINT32_MAX
#define DP_REWIND_PAGE_COST ((uint64_t)DP_REWIND_PAGE + (uint64_t)sizeof(uint32_t))

struct dp_rewind_slab {
  void *raw_data;
  uint8_t *pages;
  uint32_t *refs;
  uint32_t *free_next;
  uint32_t cap;
  uint32_t free_head;
  uint32_t used;
};

static uint64_t pages_of(uint64_t size) { return (size + DP_REWIND_PAGE - 1u) / DP_REWIND_PAGE; }

static void free_slab_storage(dp_rewind_slab *s) {
  if (!s) return;
  free(s->raw_data);
  free(s->refs);
  free(s->free_next);
  memset(s, 0, sizeof *s);
  s->free_head = DP_REWIND_NO_PAGE;
}

static int init_slab_storage(dp_rewind_slab *s, uint32_t cap) {
  memset(s, 0, sizeof *s);
  s->free_head = DP_REWIND_NO_PAGE;
  if (cap == 0u || cap > 65535u) return 0;

  size_t raw_bytes = (size_t)cap * DP_REWIND_PAGE + DP_REWIND_PAGE;
  void *raw = malloc(raw_bytes);
  uint32_t *refs = (uint32_t *)calloc(cap, sizeof(uint32_t));
  uint32_t *free_next = (uint32_t *)malloc((size_t)cap * sizeof(uint32_t));
  if (!raw || !refs || !free_next) {
    free(raw);
    free(refs);
    free(free_next);
    return 0;
  }

  uintptr_t aligned = ((uintptr_t)raw + (uintptr_t)(DP_REWIND_PAGE - 1u)) & ~(uintptr_t)(DP_REWIND_PAGE - 1u);
  s->raw_data = raw;
  s->pages = (uint8_t *)aligned;
  s->refs = refs;
  s->free_next = free_next;
  s->cap = cap;
  s->used = 0u;
  s->free_head = 0u;
  for (uint32_t i = 0u; i + 1u < cap; i++) s->free_next[i] = i + 1u;
  s->free_next[cap - 1u] = DP_REWIND_NO_PAGE;
  return 1;
}

static uint32_t choose_slab_pages(const dp_rewind *rw) {
  uint32_t cap = DP_REWIND_SLAB_PAGES;
  uint64_t limit_pages = rw->bytes_most / DP_REWIND_PAGE + 1u;
  if (limit_pages < (uint64_t)cap) {
    cap = (uint32_t)limit_pages;
    if (cap < 16u) cap = 16u;
  }
  return cap;
}

static uint32_t alloc_page(dp_rewind *rw) {
  /* Fast path: reuse a free slot from an existing loaded slab starting at hint. */
  if (rw->slab_count > 0u) {
    uint32_t start = rw->alloc_slab_hint < rw->slab_count ? rw->alloc_slab_hint : 0u;
    for (uint32_t step = 0u; step < rw->slab_count; step++) {
      uint32_t idx = (start + step) % rw->slab_count;
      dp_rewind_slab *s = &rw->slabs[idx];
      if (s->pages && s->free_head != DP_REWIND_NO_PAGE) {
        uint32_t slot = s->free_head;
        s->free_head = s->free_next[slot];
        s->refs[slot] = 1u;
        s->used++;
        rw->alloc_slab_hint = idx;
        rw->bytes_held += DP_REWIND_PAGE_COST;
        return (idx << 16) | slot;
      }
    }
  }

  /* Reuse a previously released slab header slot if one exists. */
  uint32_t target_idx = rw->slab_count;
  for (uint32_t i = 0u; i < rw->slab_count; i++) {
    if (!rw->slabs[i].pages) {
      target_idx = i;
      break;
    }
  }
  if (target_idx == rw->slab_count) {
    if (rw->slab_count >= 65534u) return DP_REWIND_NO_PAGE;
    if (rw->slab_count >= rw->slab_cap) {
      uint32_t ncap = rw->slab_cap ? rw->slab_cap * 2u : 8u;
      if (ncap > 65534u) ncap = 65534u;
      dp_rewind_slab *ns = (dp_rewind_slab *)realloc(rw->slabs, (size_t)ncap * sizeof(*ns));
      if (!ns) return DP_REWIND_NO_PAGE;
      rw->slabs = ns;
      rw->slab_cap = ncap;
    }
    rw->slab_count++;
  }

  dp_rewind_slab *s = &rw->slabs[target_idx];
  if (!init_slab_storage(s, choose_slab_pages(rw))) {
    if (target_idx + 1u == rw->slab_count) rw->slab_count--;
    return DP_REWIND_NO_PAGE;
  }

  uint32_t slot = s->free_head;
  s->free_head = s->free_next[slot];
  s->refs[slot] = 1u;
  s->used++;
  rw->alloc_slab_hint = target_idx;
  rw->bytes_held += DP_REWIND_PAGE_COST;
  return (target_idx << 16) | slot;
}

static uint8_t *page_bytes(const dp_rewind *rw, uint32_t id) {
  uint32_t si = id >> 16;
  uint32_t slot = id & 0xFFFFu;
  return rw->slabs[si].pages + (size_t)slot * DP_REWIND_PAGE;
}

static void ref_page(dp_rewind *rw, uint32_t id) {
  uint32_t si = id >> 16;
  uint32_t slot = id & 0xFFFFu;
  rw->slabs[si].refs[slot]++;
}

static void drop_page(dp_rewind *rw, uint32_t id) {
  if (id == DP_REWIND_NO_PAGE) return;
  uint32_t si = id >> 16;
  uint32_t slot = id & 0xFFFFu;
  if (si >= rw->slab_count) return;
  dp_rewind_slab *s = &rw->slabs[si];
  if (!s->refs || slot >= s->cap || s->refs[slot] == 0u) return;
  if (--s->refs[slot] > 0u) return;

  s->free_next[slot] = s->free_head;
  s->free_head = slot;
  s->used--;
  rw->bytes_held -= DP_REWIND_PAGE_COST;
  rw->alloc_slab_hint = si;

  /* Keep up to 2 warm empty slabs for zero-malloc churn; release excess empty slabs cleanly. */
  if (s->used == 0u) {
    uint32_t empty_loaded = 0u;
    for (uint32_t i = 0u; i < rw->slab_count; i++) {
      if (rw->slabs[i].pages && rw->slabs[i].used == 0u) empty_loaded++;
    }
    if (empty_loaded > 2u) free_slab_storage(s);
  }
}

static void drop_point(dp_rewind *rw, dp_rewind_point *point) {
  for (int p = 0; p < point->part_count; p++) {
    uint64_t count = pages_of(point->part_size[p]);
    if (point->pages[p]) {
      for (uint64_t i = 0; i < count; i++) drop_page(rw, point->pages[p][i]);
      rw->bytes_held -= count * sizeof(uint32_t);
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
  for (uint32_t i = 0u; i < rw->slab_count; i++) free_slab_storage(&rw->slabs[i]);
  free(rw->slabs);
  free(rw->inputs);
  memset(rw, 0, sizeof *rw);
}

int dp_rewind_due(const dp_rewind *rw) {
  return rw && rw->inputs && !rw->too_large && rw->frames >= rw->next_due;
}

int dp_rewind_keep(dp_rewind *rw, const dp_state_part *parts, int part_count) {
  if (!rw || !rw->inputs || !parts || part_count <= 0 || part_count > DP_REWIND_MOST_PARTS) return 0;
  rw->next_due = rw->frames + rw->every_frames;

  /* Short-circuit immediately before scanning/allocating if one snapshot alone exceeds bytes_most. */
  uint64_t total_pages = 0u;
  for (int p = 0; p < part_count; p++) {
    uint64_t count = pages_of(parts[p].size);
    if (count > 0u && (!parts[p].bytes || count > SIZE_MAX / sizeof(uint32_t))) return 0;
    if (count > UINT64_MAX - total_pages) {
      rw->too_large = 1;
      return 0;
    }
    total_pages += count;
  }
  const uint64_t min_per_page = DP_REWIND_PAGE_COST + (uint64_t)sizeof(uint32_t);
  if (total_pages > rw->bytes_most / min_per_page) {
    rw->too_large = 1;
    return 0;
  }
  rw->too_large = 0;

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
    point->pages[p] = (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
    if (!point->pages[p]) {
      point->part_size[p] = 0u;
      ok = 0;
      break;
    }
    for (uint64_t j = 0; j < count; j++) point->pages[p][j] = DP_REWIND_NO_PAGE;
    rw->bytes_held += count * sizeof(uint32_t);
    uint64_t before_count = (before && p < before->part_count) ? pages_of(before->part_size[p]) : 0u;
    for (uint64_t i = 0; i < count; i++) {
      const uint8_t *now = parts[p].bytes + i * DP_REWIND_PAGE;
      size_t length = (i + 1u == count && size % DP_REWIND_PAGE) ? (size_t)(size % DP_REWIND_PAGE) : DP_REWIND_PAGE;
      uint32_t same = i < before_count ? before->pages[p][i] : DP_REWIND_NO_PAGE;
      /* a last page shorter than a whole one is zeros after its end, in the copy as in what it is compared with */
      if (same != DP_REWIND_NO_PAGE && memcmp(page_bytes(rw, same), now, length) == 0 &&
          (length == DP_REWIND_PAGE || i + 1u == before_count)) {
        ref_page(rw, same);
        point->pages[p][i] = same;
        continue;
      }
      uint32_t id = alloc_page(rw);
      if (id == DP_REWIND_NO_PAGE) {
        ok = 0;
        break;
      }
      uint8_t *dst = page_bytes(rw, id);
      memcpy(dst, now, length);
      if (length < DP_REWIND_PAGE) memset(dst + length, 0, DP_REWIND_PAGE - length);
      point->pages[p][i] = id;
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
    rw->too_large = 1;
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
      memcpy(parts[p].bytes + i * DP_REWIND_PAGE, page_bytes(rw, point->pages[p][i]), length);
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

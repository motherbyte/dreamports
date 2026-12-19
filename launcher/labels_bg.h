/*
 * Cached drifting blue-tinted pixel-art background rows matching
 * dreamports.net (src/components/Labels.astro and src/scripts/labels.ts).
 * Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_LABELS_BG_H
#define DREAMPORTS_LAUNCHER_LABELS_BG_H

#include "mark.h"
#include "theme.h"
#include "ui_draw.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp_labels_bg dp_labels_bg;

dp_labels_bg *dp_labels_bg_create(void);
void dp_labels_bg_destroy(dp_labels_bg *bg);

/**
 * Reads `<labels_dir>/labels.json`, filters entries active at `now_utc_ms` (within
 * 30 UTC days of `start` `YYYY-MM-DD`, matching `src/scripts/labels.ts`; pass `<= 0`
 * to use the current UTC wall clock), decodes each label image (`240 x 60` PNG or
 * lossless WebP) inside `labels_dir`, and invalidates cached row strips so the next
 * draw places them into the rows furthest from the center first.
 * Missing or empty `labels.json` clears any loaded labels and returns 0.
 * Returns the number of active community labels loaded.
 */
int dp_labels_bg_load_dir(dp_labels_bg *bg, const char *labels_dir, int64_t now_utc_ms);

/** Returns the number of active community labels currently loaded into `bg`. */
int dp_labels_bg_label_count(const dp_labels_bg *bg);

/**
 * Draws the radial page-glow background and (when `show_rows != 0`) the cached
 * drifting 60px rows of the site's own scenes (label_scenes.c), cleared around the game: the clearing is
 * `card_w` * 1.6 wide and centred on the game's row, `row_y` from the top.
 */
void dp_labels_bg_draw(
  dp_labels_bg *bg,
  uint32_t *fb,
  int w,
  int h,
  int card_w,
  int row_y,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int show_rows,
  dp_ui_bg_cache *bg_cache
);

/**
 * As dp_labels_bg_draw(), with the rows at `level` of 256: the site's `.labels` fading as a full-screen view comes
 * and goes. 256 draws them as dp_labels_bg_draw() does, 0 not at all.
 */
void dp_labels_bg_draw_level(
  dp_labels_bg *bg,
  uint32_t *fb,
  int w,
  int h,
  int card_w,
  int row_y,
  const dp_theme_palette *pal,
  dp_theme_mode mode,
  dp_motion_pref motion,
  uint64_t anim_ms,
  int level,
  dp_ui_bg_cache *bg_cache
);

#ifdef __cplusplus
}
#endif

#endif

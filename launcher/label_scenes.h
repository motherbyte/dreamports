/*
 * The pictures of the label rows behind the launcher, drawn here as dreamports.net draws them
 * (src/scripts/label-scenes/, src/scripts/label-rows.mjs, docs/LABELS.md): the same 30 kinds of
 * pixel-art scene, the same invitation, the same softening and the same rows, byte for byte, with
 * no website asked. tools/test/launcher-label-scenes.test.mjs holds the two together.
 * Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_LABEL_SCENES_H
#define DREAMPORTS_LAUNCHER_LABEL_SCENES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a place's height, a label's width, how many kinds of scene there are and how many invitations */
#define DP_LABEL_SCENE_H 60
#define DP_LABEL_PLACE 240
#define DP_LABEL_KINDS 30
#define DP_LABEL_INVITES 2

/**
 * drawScene(width, kind, seed): scene number `kind` from `seed`, `width` pixels wide and 60 tall,
 * into `rgba`, four bytes a pixel, a line at a time. Returns 0 when there is no memory to draw with.
 */
int dp_label_scene(uint8_t *rgba, int width, int kind, uint32_t seed);

/**
 * drawInvite(INVITES[words], seed): an invitation, 240 x 60, into `rgba`. `words` is 0 for
 * YOUR ART HERE and 1 for YOUR BRAND HERE. Returns 0 for other words or with no memory.
 */
int dp_label_invite(uint8_t *rgba, int words, uint32_t seed);

/**
 * steady(pixels, width, seams): a row's picture, `width` x `height`, with its flickering details
 * softened, from `in` into `out`, which must be another place in memory. `seams` are the columns
 * where a place starts. Returns 0 with no memory.
 */
int dp_label_steady(uint8_t *out, const uint8_t *in, int width, int height, const int *seams, int seam_count);

/** seedOf(row, place) and kindOf(row, place): a scene's own number and its kind, from its place. */
uint32_t dp_label_seed_of(int row, int place);
int dp_label_kind_of(int row, int place);

/** A label a row holds: which one, and in which of the row's places. */
typedef struct dp_label_held {
  int index;
  int place;
} dp_label_held;

/** One row of a screen: its places' widths, the labels it holds and where its invitation goes. */
typedef struct dp_label_row {
  int *places;
  int place_count;
  int half; /* the places' widths together, which is the width of the row's picture */
  dp_label_held *labels;
  int label_count;
  int invite_place; /* -1 for a row with no invitation */
  int invite_words;
} dp_label_row;

/** Every row of a screen, counted from the bottom. */
typedef struct dp_label_rows {
  dp_label_row *rows;
  int count;
} dp_label_rows;

/**
 * layout(width, height, labels, tall): every row of a screen `width` x `height` showing `labels`
 * labels, in rows `tall` pixels high. Returns NULL with no memory or for a screen with no size.
 */
dp_label_rows *dp_label_layout(int width, int height, int labels, int tall);
void dp_label_layout_free(dp_label_rows *rows);

/**
 * A row's picture as the site's first launcher builds it for a screen of one pixel to a picture's: each
 * place's scene, or the invitation, side by side, then softened as a whole. `rgba` holds
 * `row->half` x 60 pixels. A place a label holds is drawn as its scene. Returns 0 with no memory.
 */
int dp_label_row_picture(const dp_label_row *row, int r, uint8_t *rgba);

/**
 * Same as `dp_label_row_picture`, substituting decoded `240 x 60` RGBA community label images
 * (`label_rgbas[idx]`) into places assigned by `row->labels`, falling back to the place's scene
 * when an entry is NULL or out of range, then softening the whole row with `dp_label_steady`.
 */
int dp_label_row_picture_with_labels(
  const dp_label_row *row,
  int r,
  const uint8_t *const *label_rgbas,
  int label_count,
  uint8_t *rgba
);

#ifdef __cplusplus
}
#endif

#endif

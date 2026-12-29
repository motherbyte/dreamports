/*
 * In-memory copy decoder and asset model for the Dreamports native launcher.
 * Extracts header facts, picture sheets/textures, and playable audio clips
 * strictly in memory without writing decoded ROM/disc assets to disk.
 * Pure C11 with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_VIEWER_H
#define DREAMPORTS_LAUNCHER_VIEWER_H

#include <stddef.h>
#include <stdint.h>
#include "copies.h"
#include "disc_hash.h"
#include "module.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_VIEWER_MAX_FACTS 48u
#define DP_VIEWER_MAX_PICTURES 24u
#define DP_VIEWER_MAX_SOUNDS 24u
#define DP_VIEWER_MAX_PARTS 32u
#define DP_VIEWER_MAX_WINDOW_BYTES (4u * 1024u * 1024u)
#define DP_VIEWER_PALETTE_COUNT 5

typedef enum dp_viewer_part_kind {
  DP_VIEWER_PART_FACTS = 0,
  DP_VIEWER_PART_PICTURE = 1,
  DP_VIEWER_PART_SOUNDS = 2
} dp_viewer_part_kind;

typedef struct dp_viewer_fact {
  char label[48];
  char value[192];
} dp_viewer_fact;

typedef struct dp_viewer_picture {
  char title[64];
  uint32_t *pixels;
  int width;
  int height;
  int is_builtin_sheet;
} dp_viewer_picture;

typedef struct dp_viewer_sound {
  char title[64];
  float *left;
  float *right;
  uint32_t sample_count;
  uint32_t sample_rate;
} dp_viewer_sound;

typedef struct dp_viewer_part {
  char title[48];
  dp_viewer_part_kind kind;
  uint32_t pic_index;
} dp_viewer_part;

typedef struct dp_viewer_doc {
  int has_copy;
  int is_disc;
  char console_id[24];
  char game_title[256];
  char copy_label[256];
  char copy_path[DP_COPIES_PATH_MAX];
  char format[16];

  dp_viewer_fact facts[DP_VIEWER_MAX_FACTS];
  uint32_t fact_count;

  dp_viewer_picture pictures[DP_VIEWER_MAX_PICTURES];
  uint32_t picture_count;

  dp_viewer_sound sounds[DP_VIEWER_MAX_SOUNDS];
  uint32_t sound_count;

  dp_viewer_part parts[DP_VIEWER_MAX_PARTS];
  uint32_t part_count;

  int palette_idx;
  int bpp_mode;
  uint32_t offset_page;
  uint32_t max_pages;
  uint32_t sheet_pic_index;
  int has_sheet_pic;
  int is_2bpp_sheet;

  uint32_t scanned_palettes[4][16];
  uint32_t scanned_palette_count;

  uint8_t *raw_data;
  size_t raw_size;
  uint32_t sector_size;
} dp_viewer_doc;

/** Returns display name for built-in viewer palette `palette_idx`. */
const char *dp_viewer_palette_name(int palette_idx);

/**
 * Returns the accurate bit-depth label for `doc`'s built-in tile sheet:
 * "2bpp"/"1bpp" for NES/GB/GBC, "4bpp"/"2bpp" for SNES, and "4bpp"/"8bpp" for GBA/other.
 */
const char *dp_viewer_bpp_label(const dp_viewer_doc *doc, int bpp_mode);

/**
 * Loads facts, pictures, and playable sounds into `doc` from a game's module info
 * and an explicit copy path (or missing state when `copy_path` is NULL/empty).
 * Zero decoded copy files are written to disk.
 */
int dp_viewer_load_file(
  dp_viewer_doc *doc,
  const char *console_id,
  const char *game_title,
  const char *copy_label,
  const char *copy_path,
  const char *sha1_opt,
  const char *matched_version_opt,
  int is_disc,
  dp_module_assets_fn assets_fn,
  char *err,
  size_t err_size
);

/**
 * Loads `doc` from a module's `info` and `main_slot` state (accepting NULL or
 * unready `main_slot` cleanly so the UI can show the missing-copy prompt).
 */
int dp_viewer_load(
  dp_viewer_doc *doc,
  const dp_module_info *info,
  const dp_copy_slot_state *main_slot,
  dp_module_assets_fn assets_fn,
  char *err,
  size_t err_size
);

/**
 * Re-decodes the built-in tile/texture sheet cleanly in memory using updated
 * `palette_idx`, `bpp_mode`, and `offset_page` without re-reading disk.
 */
int dp_viewer_update_sheet(
  dp_viewer_doc *doc,
  int palette_idx,
  int bpp_mode,
  uint32_t offset_page
);

/**
 * Mixes up to `out_frames` linearly resampled stereo samples from `snd` into
 * `out_l`/`out_r`, advancing `*io_phase`. Returns 1 while more samples remain,
 * or 0 once playback reaches the end of `snd`.
 */
int dp_viewer_mix_preview(
  const dp_viewer_sound *snd,
  double *io_phase,
  double out_rate,
  float *out_l,
  float *out_r,
  int out_frames
);

/** Releases all heap memory owned by `doc`. */
void dp_viewer_free(dp_viewer_doc *doc);

#ifdef __cplusplus
}
#endif

#endif

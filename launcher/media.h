/*
 * Pure-C11 in-memory PNG / WebP Lossless (VP8L) decoder and real capture clip
 * loader for the Dreamports native launcher. Zero SDL3 dependencies; loads
 * ONLY real game captures without generating fake artwork or writing assets
 * to disk.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_MEDIA_H
#define DREAMPORTS_LAUNCHER_MEDIA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_MEDIA_MAX_CLIP_FRAMES 32u
#define DP_MEDIA_MAX_PNG_BYTES (16u * 1024u * 1024u)
#define DP_MEDIA_MAX_DIM 4096u
#define DP_MEDIA_PREVIEW_MAX_W 260
#define DP_MEDIA_PREVIEW_MAX_H 164

typedef struct dp_media_frame {
  uint32_t *pixels;
  int width;
  int height;
} dp_media_frame;

typedef dp_media_frame dp_media_image;

typedef struct dp_media_clip {
  dp_media_frame frames[DP_MEDIA_MAX_CLIP_FRAMES];
  uint32_t frame_count;
  uint32_t frame_delay_ms;
} dp_media_clip;

/**
 * Decodes an 8-bit non-interlaced PNG buffer (Gray, RGB, Indexed+PLTE/tRNS,
 * Gray+Alpha, or RGBA; all 5 PNG scanline filters; CRC-32 & Adler-32 verified)
 * into `out->pixels` (`R | G<<8 | B<<16 | A<<24`). Returns 1 on success.
 */
int dp_media_decode_png(
  const uint8_t *data,
  size_t size,
  dp_media_frame *out,
  char *err,
  size_t err_size
);

/**
 * Decodes a Lossless WebP (RIFF WEBPVP8L, RFC 9649) buffer into `out->pixels`
 * (`R | G<<8 | B<<16 | A<<24`). Rejects lossy VP8 and malformed streams cleanly.
 * Returns 1 on success.
 */
int dp_media_decode_webp_lossless(
  const uint8_t *data,
  size_t size,
  dp_media_frame *out,
  char *err,
  size_t err_size
);

/** Loads and decodes a PNG file from disk into `out` cleanly. */
int dp_media_load_png_file(
  const char *path,
  dp_media_frame *out,
  char *err,
  size_t err_size
);

/**
 * Encodes a top-down 8-bit RGBA (`R | G<<8 | B<<16 | A<<24`) pixel buffer into
 * an uncompressed zlib stored-deflate PNG (with CRC-32 and Adler-32) and writes
 * it atomically (with fsync) to `path`. If `stride_px <= 0`, `width` is used.
 * Returns 1 on success, or 0 with `err` populated.
 */
int dp_media_write_png(
  const char *path,
  const uint32_t *rgba,
  int width,
  int height,
  int stride_px,
  char *err,
  size_t err_size
);

/** Loads and decodes either a PNG or Lossless WebP (VP8L) image file into `out`. */
int dp_media_load_image_file(
  const char *path,
  dp_media_frame *out,
  char *err,
  size_t err_size
);

/** Downscales `src` preserving aspect ratio to fit within `max_w x max_h` into `dst`. */
int dp_media_downscale_fit(
  const dp_media_frame *src,
  int max_w,
  int max_h,
  dp_media_frame *dst
);

/**
 * Searches real capture locations for `game_id` (`<media_dir>/<game_id>-dreamport-still.webp`,
 * `<media_dir>/<game_id>-still.webp`, `<mod_dir>/<game_id>-clip/NNN.png`,
 * `<mod_dir>/<game_id>-clip.png`, `<mod_dir>/<game_id>.png`,
 * `<media_dir>/<game_id>-dreamport-share.png`, and `public/media/...`).
 * Returns 1 if one or more real capture frames loaded, 0 when none are present.
 */
int dp_media_load_clip(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  const char *media_dir,
  dp_media_clip *out
);

/** Convenience alias for `dp_media_load_clip` using full preview naming. */
int dp_media_load_preview(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  const char *media_dir,
  dp_media_clip *out
);

/** Alpha-blends `src` scaled cleanly into `dst_w x dst_h` at `(dx, dy, dw, dh)` clipped cleanly. */
void dp_media_blit_scaled(
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dx,
  int dy,
  int dw,
  int dh,
  const dp_media_frame *src,
  int corner_radius
);

/** Releases a decoded frame cleanly. */
void dp_media_frame_free(dp_media_frame *frame);

/** Releases all frames inside a capture clip cleanly. */
void dp_media_clip_free(dp_media_clip *clip);

#ifdef __cplusplus
}
#endif

#endif

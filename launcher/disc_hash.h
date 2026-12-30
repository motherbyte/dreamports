/*
 * Streaming SHA-1 and disc-image hashing (.cue, CSO/ZSO, CHD v3-v5, ISO, BIN,
 * GCM, and raw cartridges) matching Dreamports' browser and CLI verification.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_DISC_HASH_H
#define DREAMPORTS_LAUNCHER_DISC_HASH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Works `blocks` blocks of 64 bytes, one after another from `data`, into a SHA-1's five words. */
typedef void (*dp_sha1_blocks_fn)(uint32_t state[5], const uint8_t *data, size_t blocks);

/** Streaming FIPS 180-4 SHA-1 context. */
typedef struct dp_sha1_ctx {
  uint32_t state[5];
  uint64_t count;
  uint8_t buffer[64];
  dp_sha1_blocks_fn blocks;
} dp_sha1_ctx;

/** Initializes a streaming SHA-1 context, to be worked with the processor's own SHA-1 instructions where it has them. */
void dp_sha1_init(dp_sha1_ctx *ctx);

/** Like dp_sha1_init(), but always worked in plain C, which every processor can. */
void dp_sha1_init_plain(dp_sha1_ctx *ctx);

/** Which way dp_sha1_init() picks on this processor: "x86", "arm" or "plain". */
const char *dp_sha1_way(void);

/** Feeds `len` bytes into `ctx`. */
void dp_sha1_update(dp_sha1_ctx *ctx, const uint8_t *data, size_t len);

/** Finalizes `ctx` into `out_hex` as 40 lowercase hex digits plus NUL. */
void dp_sha1_final_hex(dp_sha1_ctx *ctx, char out_hex[41]);

/** Bytes a copy's mark takes: 40 lowercase hex digits plus NUL. */
#define DP_IMAGE_MARK_SIZE 41

/** Output metadata produced by dp_hash_file_image(). */
typedef struct dp_hash_result {
  char sha1[41];
  uint64_t size_bytes;
  int is_disc;
  char format[16];
  char detail[128];
  char mark[DP_IMAGE_MARK_SIZE]; /* The file as it was read, as dp_image_mark() gives it, or empty when none can be trusted. */
} dp_hash_result;

/** Bounded metadata returned by dp_copy_read_window(). */
typedef struct dp_disc_window_info {
  uint64_t image_size;
  uint32_t bytes_read;
  int is_disc;
  char format[16];
  int track_count;
  int has_audio_track;
  uint32_t data_sector_size;
} dp_disc_window_info;

/** Optional progress callback for streaming file/disc hashing. */
typedef void (*dp_hash_progress_fn)(uint64_t done_bytes, uint64_t total_bytes, void *userdata);

/**
 * Computes the SHA-1 and byte size of `path`. When `is_disc` is non-zero,
 * inspects .cue, CSO/ZSO, and CHD formats so compressed or multi-file discs
 * hash the exact uncompressed image stream used by Dreamports on the web.
 *
 * Returns 1 on success, 0 on failure (writing a reason to `error_buf`).
 */
int dp_hash_file_image(
  const char *path,
  int is_disc,
  uint64_t max_bytes,
  dp_hash_result *out,
  char *error_buf,
  size_t error_size
);

/**
 * Like `dp_hash_file_image`, with optional cooperative cancellation
 * (`cancel_flag != NULL && *cancel_flag != 0`) and byte-level progress callback.
 * Returns 1 on success, or 0 on error or cancellation.
 */
int dp_hash_file_image_ex(
  const char *path,
  int is_disc,
  uint64_t max_bytes,
  volatile int *cancel_flag,
  dp_hash_progress_fn on_progress,
  void *progress_userdata,
  dp_hash_result *out,
  char *error_buf,
  size_t error_size
);

/**
 * Marks the file at `path` as it stands on the disk: from its size and when it was last written, and for a .cue those
 * of every track it names too. While the mark stays the same nothing of it was written, so a copy that was hashed once
 * is known without reading it again, as the site knows one by its name, size and date (kit/copy/page.js).
 *
 * Returns 1 with the mark in `out`, or 0 with `out` empty when there is none to trust: a file that can't be read, or
 * one written in the last few seconds, which could be written again within the same second.
 */
int dp_image_mark(const char *path, int is_disc, char out[DP_IMAGE_MARK_SIZE]);

/**
 * Inspects `cue_path` to see if it is a .cue sheet and extracts the resolved
 * track file paths (kept strictly within the .cue's own directory).
 *
 * Returns 1 if `cue_path` is a readable valid .cue (with `*out_count` set),
 * or 0 if it is not a .cue or fails validation.
 */
int dp_cue_list_tracks(
  const char *cue_path,
  char paths_out[][4096],
  int max_tracks,
  int *out_count,
  char *error_buf,
  size_t error_size
);

/**
 * Reads up to `want_len` bytes (capped at 16 MiB) starting at logical image
 * `offset` from `path` strictly in memory, handling raw cartridges, ISOs,
 * .cue/.bin tracks, CSO/ZSO blocks, and CHD v3-v5 hunks.
 *
 * Returns 1 on success (with `out_info` populated when non-NULL), 0 on error.
 */
int dp_copy_read_window(
  const char *path,
  int is_disc,
  uint64_t offset,
  uint8_t *dst,
  size_t want_len,
  dp_disc_window_info *out_info,
  char *error_buf,
  size_t error_size
);

/**
 * Reads up to `max_frames` stereo 16-bit PCM frames (44100 Hz) from the first
 * CD-DA audio track of a .cue or CHD disc image into `*out_pcm_stereo`
 * (caller frees). Returns 1 if an audio track was decoded, 0 otherwise.
 */
int dp_disc_read_audio_preview(
  const char *path,
  uint32_t max_frames,
  int16_t **out_pcm_stereo,
  uint32_t *out_frames,
  char *error_buf,
  size_t error_size
);

#ifdef __cplusplus
}
#endif

#endif

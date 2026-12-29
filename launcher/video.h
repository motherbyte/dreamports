/*
 * The recordings the site plays on its cards, played here the same way: an MP4 file of one H.264 track (h264.h),
 * read whole into memory and decoded one frame at a time, looping, never all at once. Zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_VIDEO_H
#define DREAMPORTS_LAUNCHER_VIDEO_H

#include <stddef.h>
#include <stdint.h>

#include "h264.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_VIDEO_MAX_FILE_BYTES (32u * 1024u * 1024u)

typedef struct dp_video dp_video;

/** Opens a recording, checking it can be played: its first picture is decoded. NULL, with a reason in `err`, if not. */
dp_video *dp_video_open(const char *path, char *err, size_t err_size);
dp_video *dp_video_open_memory(const uint8_t *data, size_t len, char *err, size_t err_size);
void dp_video_close(dp_video *v);

int dp_video_width(const dp_video *v);
int dp_video_height(const dp_video *v);
uint32_t dp_video_frame_count(const dp_video *v);
/** When frame `i` starts, in milliseconds from the first, and the whole recording's length. */
uint32_t dp_video_frame_start_ms(const dp_video *v, uint32_t i);
uint32_t dp_video_duration_ms(const dp_video *v);

/** The frame `ms` milliseconds into the recording, looping. */
uint32_t dp_video_frame_at(const dp_video *v, uint64_t ms);

/** Index of the frame on show, -1 before the first. */
int dp_video_current(const dp_video *v);

/**
 * Decodes forward to frame `index`, going round from the start if it's behind the one on show; `max_steps` caps the
 * frames decoded in one call, so a slow moment skips ahead next time rather than stalls. Returns 1 if a new frame
 * is on show, 0 if not, -1 if the recording broke (then it stays on its last good frame).
 */
int dp_video_seek(dp_video *v, uint32_t index, int max_steps);

/** The frame on show, as decoded. */
const dp_h264_frame *dp_video_yuv(const dp_video *v);

/** The frame on show as `R | G<<8 | B<<16 | A<<24` pixels, its own size, `stride` pixels a row. */
void dp_video_to_rgba(const dp_video *v, uint32_t *dst, int stride);

typedef struct dp_video_async dp_video_async;

/** Decoded frame handed off from the background H.264 worker thread (double/ring-buffered). */
typedef struct dp_video_async_frame {
  int frame_index;       /* display-order frame index (>= 0) */
  int width;
  int height;
  const uint32_t *rgba;  /* R | G<<8 | B<<16 | A<<24, stride == width */
  const uint8_t *y;      /* luma plane, stride == stride_y */
  const uint8_t *u;      /* chroma U plane, stride == stride_c */
  const uint8_t *v;      /* chroma V plane, stride == stride_c */
  int stride_y;
  int stride_c;
  int full_range;        /* 1 = full range [0..255], 0 = limited [16..235] */
  int matrix;            /* H.264 matrix_coefficients (5 or 6 = BT.601, else BT.709) */
} dp_video_async_frame;

/**
 * Opens an MP4 H.264 recording asynchronously on a dedicated background worker thread
 * (zero SDL3 dependency). Decodes frame 0, caches loop-wrap frame 0, and pre-decodes
 * ahead-of-time frames off the UI thread. Returns NULL on immediate setup error.
 */
dp_video_async *dp_video_async_open(const char *path, char *err, size_t err_size);

/**
 * Non-blocking poll for the decoded frame matching the current playback clock.
 * Returns 1 and fills `out` when a frame is ready (pointers remain valid until the next
 * `dp_video_async_poll_frame()` or `dp_video_async_close()`), 0 while still opening/decoding
 * frame 0, or -1 if opening/decoding failed permanently.
 */
int dp_video_async_poll_frame(dp_video_async *a, dp_video_async_frame *out);

/** Updates the target playback clock (ms from start, looping seamlessly) and wakes the worker. */
void dp_video_async_advance(dp_video_async *a, uint64_t time_ms);

/** Requests shutdown, joins the worker thread cleanly, and frees all resources. */
void dp_video_async_close(dp_video_async *a);

int dp_video_async_width(const dp_video_async *a);
int dp_video_async_height(const dp_video_async *a);
uint32_t dp_video_async_frame_count(const dp_video_async *a);
uint32_t dp_video_async_duration_ms(const dp_video_async *a);
const char *dp_video_async_error(const dp_video_async *a);

#ifdef __cplusplus
}
#endif

#endif

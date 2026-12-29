/*
 * Lock-free pull-based stereo audio ring buffer, 4-point Hermite resampler,
 * click-free gain/clear/overrun smoothing, and bounded dynamic rate controller
 * for the Dreamports native launcher.
 *
 * Threading model: single-producer (emulation thread calls dp_audio_push),
 * single-consumer (audio output thread calls dp_audio_pull). Volume, mute,
 * fade-clear, and telemetry functions are lock-free and safe from any thread.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_AUDIO_H
#define DREAMPORTS_LAUNCHER_AUDIO_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Snapshot of lock-free ring fill, rate adjustment, and drop/underrun counters. */
typedef struct dp_audio_stats {
  uint64_t queued_frames;
  uint64_t capacity_frames;
  uint64_t target_frames;
  uint64_t overrun_frames;
  uint64_t underruns;
  uint64_t overruns;
  double rate_adjust;
  double in_rate;
  double out_rate;
  float volume;
  int muted;
} dp_audio_stats;

/** Lock-free SPSC stereo float ring buffer with dynamic linear resampling. */
typedef struct dp_audio {
  double in_rate;
  double out_rate;
  uint64_t capacity;
  uint64_t mask;
  uint64_t target_frames;
  uint64_t overrun_frames;
  float *ring; /* capacity * 2 interleaved stereo floats */

  /* Monotonic frame counters: producer owns write_idx, consumer owns read_idx. */
  _Atomic uint64_t write_idx;
  _Atomic uint64_t read_idx;

  /* Lock-free gain, mute, clear-fade, start-hold, and telemetry storage (floats/doubles stored via memcpy). */
  _Atomic uint32_t volume_bits;
  _Atomic int muted;
  _Atomic uint64_t underruns;
  _Atomic uint64_t overruns;
  _Atomic uint64_t rate_adjust_bits;
  _Atomic uint64_t clear_gen;
  _Atomic uint64_t clear_target_idx;
  _Atomic int start_hold;

  /* Consumer-thread-only resampling, PI controller, gain ramp, crossfade, and underrun fade state. */
  double phase;
  double smoothed_err;
  double integral;
  float last_l;
  float last_r;
  float prev_l;
  float prev_r;
  int has_prev;
  float fade_coeff;
  int has_played;
  int in_underrun;
  int recovery_pos;
  int recovery_len;

  float cur_gain;
  float ramp_target_gain;
  float gain_step;
  int gain_ramp_len;
  int gain_ramp_rem;
  int gain_ready;

  float xfade_l;
  float xfade_r;
  int xfade_pos;
  int xfade_len;

  uint64_t seen_clear_gen;
  int clear_fade_pos;
  int clear_fade_len;
  int waiting_start;
  uint64_t start_hold_waited;
} dp_audio;

/** Initializes the ring buffer for input rate `in_rate` and device rate `out_rate`. Returns 1 on success, 0 on error. */
int dp_audio_init(dp_audio *audio, double in_rate, double out_rate);

/** Frees internal ring memory. Caller must ensure no producer or consumer thread is still active. */
void dp_audio_free(dp_audio *audio);

/** Clears buffered samples and resets resampler/controller state while keeping volume and mute settings. */
void dp_audio_reset(dp_audio *audio);

/**
 * Lock-free producer-side clear: discards buffered samples ahead of the consumer and
 * triggers a short fade-out to silence on the audio thread without stopping playback.
 */
void dp_audio_fade_clear(dp_audio *audio);

/**
 * Enables or disables startup/resume muted hold until the ring accumulates target_frames/2,
 * preventing initial underruns and dynamic-rate pitch sag when playback starts or resumes.
 */
void dp_audio_set_start_hold(dp_audio *audio, int enabled);

/** Producer-thread helper that pushes `frames` (or target_frames/2 if <= 0) of stereo silence. */
int dp_audio_prefill_silence(dp_audio *audio, int frames);

/** Producer-thread push of `frames` planar stereo floats. Returns 1 if all frames fit, 0 if truncated/invalid. */
int dp_audio_push(dp_audio *audio, const float *left, const float *right, int frames);

/** Consumer-thread pull of `out_frames` interleaved stereo floats. Always fills `out_frames`; returns frames written. */
int dp_audio_pull(dp_audio *audio, float *interleaved_out, int out_frames);

/** Sets output gain in [0.0, 2.0] cleanly from any thread. */
void dp_audio_set_volume(dp_audio *audio, float volume);

/** Enables or disables mute cleanly from any thread. */
void dp_audio_set_muted(dp_audio *audio, int muted);

/** Reads a lock-free telemetry snapshot from any thread. */
void dp_audio_get_stats(const dp_audio *audio, dp_audio_stats *out);

#ifdef __cplusplus
}
#endif

#endif

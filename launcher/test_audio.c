/*
 * Standalone unit, clock-skew soak, and SPSC concurrency tests for
 * launcher/audio.h and launcher/audio.c.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

#define ASSERT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
      return 1;                                                               \
    }                                                                         \
  } while (0)

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int test_passthrough_1to1(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));

  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.capacity_frames >= 48000u);
  ASSERT_TRUE(st.target_frames == 2400u);
  ASSERT_TRUE(st.overrun_frames == 9600u);

  const int n = 2400;
  float *in_l = (float *)malloc((size_t)n * sizeof(float));
  float *in_r = (float *)malloc((size_t)n * sizeof(float));
  float *out = (float *)malloc((size_t)n * 2u * sizeof(float));
  ASSERT_TRUE(in_l && in_r && out);

  for (int i = 0; i < n; i++) {
    in_l[i] = sinf((float)(2.0 * M_PI * 440.0 * i / 48000.0)) * 0.75f;
    in_r[i] = cosf((float)(2.0 * M_PI * 880.0 * i / 48000.0)) * 0.60f;
  }

  ASSERT_TRUE(dp_audio_push(&audio, in_l, in_r, n));
  int got = dp_audio_pull(&audio, out, 1024);
  ASSERT_TRUE(got == 1024);

  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);
  ASSERT_TRUE(st.overruns == 0u);
  ASSERT_TRUE(fabs(st.rate_adjust) < 1e-12);

  for (int i = 0; i < 1024; i++) {
    ASSERT_TRUE(out[i * 2] == in_l[i]);
    ASSERT_TRUE(out[i * 2 + 1] == in_r[i]);
  }

  free(in_l);
  free(in_r);
  free(out);
  dp_audio_free(&audio);
  return 0;
}

static int check_resampler_sine(double in_rate, double out_rate) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, in_rate, out_rate));

  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);

  /* Prefill exactly to target_frames so rate_adjust starts near zero. */
  int total_in = (int)st.target_frames + (int)llround(in_rate * 0.25);
  float *in_l = (float *)malloc((size_t)total_in * sizeof(float));
  float *in_r = (float *)malloc((size_t)total_in * sizeof(float));
  ASSERT_TRUE(in_l && in_r);

  const double freq_l = 440.0;
  const double freq_r = 660.0;
  for (int i = 0; i < total_in; i++) {
    in_l[i] = (float)(0.8 * sin(2.0 * M_PI * freq_l * (double)i / in_rate));
    in_r[i] = (float)(0.7 * sin(2.0 * M_PI * freq_r * (double)i / in_rate));
  }

  /* Prefill below target_frames by one chunk so post-push avail sits right on target_frames. */
  int step_in = (int)llround((256.0 * in_rate) / out_rate);
  int pos = (int)st.target_frames - step_in;
  if (pos < 0) pos = 0;
  ASSERT_TRUE(dp_audio_push(&audio, in_l, in_r, pos));

  const int pull_chunk = 256;
  float out[256 * 2];
  double in_acc = 0.0;
  int out_index = 0;
  double max_err = 0.0;

  for (int step = 0; step < 30; step++) {
    in_acc += ((double)pull_chunk * in_rate) / out_rate;
    int push_n = (int)floor(in_acc);
    in_acc -= (double)push_n;
    if (pos + push_n > total_in) push_n = total_in - pos;
    if (push_n > 0) {
      ASSERT_TRUE(dp_audio_push(&audio, in_l + pos, in_r + pos, push_n));
      pos += push_n;
    }

    ASSERT_TRUE(dp_audio_pull(&audio, out, pull_chunk) == pull_chunk);
    for (int i = 0; i < pull_chunk; i++) {
      double t = (double)out_index / out_rate;
      double exp_l = 0.8 * sin(2.0 * M_PI * freq_l * t);
      double exp_r = 0.7 * sin(2.0 * M_PI * freq_r * t);
      double dl = fabs((double)out[i * 2] - exp_l);
      double dr = fabs((double)out[i * 2 + 1] - exp_r);
      if (dl > max_err) max_err = dl;
      if (dr > max_err) max_err = dr;
      out_index++;
    }
  }

  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);
  ASSERT_TRUE(st.overruns == 0u);
  ASSERT_TRUE(max_err < 0.01);

  free(in_l);
  free(in_r);
  dp_audio_free(&audio);
  return 0;
}

static int test_resampling_rates(void) {
  ASSERT_TRUE(check_resampler_sine(32768.0, 48000.0) == 0);
  ASSERT_TRUE(check_resampler_sine(32728.5, 48000.0) == 0);
  ASSERT_TRUE(check_resampler_sine(44100.0, 48000.0) == 0);
  return 0;
}

static int test_underrun_and_recovery(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));

  float out[1024 * 2];
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  for (int i = 0; i < 256 * 2; i++) ASSERT_TRUE(out[i] == 0.0f);

  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 1u);

  dp_audio_reset(&audio);

  float l[512];
  float r[512];
  for (int i = 0; i < 512; i++) {
    l[i] = 0.5f;
    r[i] = -0.5f;
  }
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 256));

  /* Drain 256 valid samples and enter underrun within the same pull of 1024 frames. */
  ASSERT_TRUE(dp_audio_pull(&audio, out, 1024) == 1024);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 1u);

  /* First sample after entering underrun starts decaying smoothly instead of hard-stepping to zero. */
  int first_fade = -1;
  for (int i = 250; i < 300; i++) {
    if (out[i * 2] < 0.4999f) {
      first_fade = i;
      break;
    }
  }
  ASSERT_TRUE(first_fade >= 256 && first_fade <= 265);
  ASSERT_TRUE(out[first_fade * 2] > 0.40f && out[first_fade * 2] < 0.50f);
  ASSERT_TRUE(out[first_fade * 2 + 1] < -0.40f && out[first_fade * 2 + 1] > -0.50f);

  /* Pull more silence until fade settles completely to zero. */
  for (int k = 0; k < 4; k++) {
    ASSERT_TRUE(dp_audio_pull(&audio, out, 1024) == 1024);
  }
  ASSERT_TRUE(out[1023 * 2] == 0.0f);
  ASSERT_TRUE(out[1023 * 2 + 1] == 0.0f);

  /* Push fresh samples and verify clean ramp-up recovery without incrementing underruns further. */
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 512));
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 1u);
  ASSERT_TRUE(out[0] > 0.0f && out[0] < 0.5f);
  ASSERT_TRUE(fabsf(out[255 * 2] - 0.5f) < 1e-6f);
  ASSERT_TRUE(fabsf(out[255 * 2 + 1] + 0.5f) < 1e-6f);

  dp_audio_free(&audio);
  return 0;
}

static int test_overrun_cap(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));

  const int total = 19200; /* 400 ms at 48 kHz (> 200 ms overrun threshold) */
  float *l = (float *)malloc((size_t)total * sizeof(float));
  float *r = (float *)malloc((size_t)total * sizeof(float));
  ASSERT_TRUE(l && r);

  for (int i = 0; i < total; i++) {
    l[i] = (float)i;
    r[i] = -(float)i;
  }

  ASSERT_TRUE(dp_audio_push(&audio, l, r, total));

  float out[512 * 2];
  ASSERT_TRUE(dp_audio_pull(&audio, out, 512) == 512);

  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.overruns == 1u);
  ASSERT_TRUE(st.queued_frames <= st.overrun_frames);
  ASSERT_TRUE(out[0] >= (float)(total - st.target_frames - 1u));
  ASSERT_TRUE(out[1] <= -(float)(total - st.target_frames - 1u));

  free(l);
  free(r);
  dp_audio_free(&audio);
  return 0;
}

static int test_volume_and_mute(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));

  float l[2400];
  float r[2400];
  for (int i = 0; i < 2400; i++) {
    l[i] = 0.8f;
    r[i] = -0.4f;
  }
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 2400));

  dp_audio_set_volume(&audio, 0.25f);
  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(fabsf(st.volume - 0.25f) < 1e-6f);
  ASSERT_TRUE(st.muted == 0);

  float out[256 * 2];
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  for (int i = 0; i < 256; i++) {
    ASSERT_TRUE(fabsf(out[i * 2] - 0.2f) < 1e-5f);
    ASSERT_TRUE(fabsf(out[i * 2 + 1] + 0.1f) < 1e-5f);
  }

  dp_audio_set_muted(&audio, 1);
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  /* 5 ms (240 frames at 48 kHz) smooth gain ramp to 0.0f without hard step click. */
  ASSERT_TRUE(out[0] > 0.15f && out[0] < 0.2f);
  for (int i = 1; i < 240; i++) {
    ASSERT_TRUE(out[i * 2] <= out[(i - 1) * 2] + 1e-6f);
    ASSERT_TRUE(fabsf(out[i * 2] - out[(i - 1) * 2]) < 0.002f);
  }
  for (int i = 240; i < 256; i++) {
    ASSERT_TRUE(out[i * 2] == 0.0f);
    ASSERT_TRUE(out[i * 2 + 1] == 0.0f);
  }
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  for (int i = 0; i < 256 * 2; i++) ASSERT_TRUE(out[i] == 0.0f);

  /* Unmute ramps smoothly back up to 0.2f over 5 ms without click. */
  dp_audio_set_muted(&audio, 0);
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  ASSERT_TRUE(out[0] > 0.0f && out[0] < 0.005f);
  ASSERT_TRUE(fabsf(out[255 * 2] - 0.2f) < 1e-5f);
  ASSERT_TRUE(fabsf(out[255 * 2 + 1] + 0.1f) < 1e-5f);

  dp_audio_set_volume(&audio, -3.0f);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.volume == 0.0f);

  dp_audio_set_volume(&audio, 5.0f);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.volume == 2.0f);

  dp_audio_free(&audio);
  return 0;
}

static int test_fade_clear_overrun_xfade_and_start_hold(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));
  dp_audio_set_start_hold(&audio, 1);

  /* Empty pulls under start hold produce silence with zero underruns. */
  float out[512 * 2];
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  for (int i = 0; i < 256 * 2; i++) ASSERT_TRUE(out[i] == 0.0f);
  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);

  /* Push less than target_frames/2 (1200): stays held on first pull. */
  float l[2400], r[2400];
  for (int i = 0; i < 2400; i++) { l[i] = 0.6f; r[i] = -0.6f; }
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 600));
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  ASSERT_TRUE(out[0] == 0.0f);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u && st.queued_frames == 600u);

  /* Reaching target_frames/2 releases hold cleanly with zero underruns. */
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 800));
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  ASSERT_TRUE(fabsf(out[0] - 0.6f) < 1e-5f);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);

  /* Lock-free fade clear drops queued audio and fades smoothly to zero over 5 ms without underrun. */
  dp_audio_fade_clear(&audio);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.queued_frames == 0u);
  ASSERT_TRUE(dp_audio_pull(&audio, out, 300) == 300);
  ASSERT_TRUE(out[0] > 0.5f && out[0] < 0.6f);
  ASSERT_TRUE(out[299 * 2] == 0.0f);
  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);

  /* Active overrun crossfades smoothly from previous level (+0.6) to new level (-0.5). */
  dp_audio_set_start_hold(&audio, 0);
  ASSERT_TRUE(dp_audio_push(&audio, l, r, 2400));
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  for (int i = 0; i < 2400; i++) { l[i] = -0.5f; r[i] = 0.5f; }
  for (int k = 0; k < 5; k++) ASSERT_TRUE(dp_audio_push(&audio, l, r, 2400));
  ASSERT_TRUE(dp_audio_pull(&audio, out, 256) == 256);
  /* First sample stays close to +0.6 (no hard step to -0.5), settling to -0.5 by frame 128. */
  ASSERT_TRUE(out[0] > 0.4f && out[0] < 0.6f);
  ASSERT_TRUE(fabsf(out[200 * 2] + 0.5f) < 1e-5f);

  dp_audio_free(&audio);
  return 0;
}

static int run_clock_skew_soak(double in_rate, double out_rate, double skew) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, in_rate, out_rate));

  dp_audio_stats st;
  dp_audio_get_stats(&audio, &st);

  /* Prefill 50 ms target fill as playback begins. */
  int prefill = (int)st.target_frames;
  float *pre_l = (float *)calloc((size_t)prefill, sizeof(float));
  float *pre_r = (float *)calloc((size_t)prefill, sizeof(float));
  ASSERT_TRUE(pre_l && pre_r);
  ASSERT_TRUE(dp_audio_push(&audio, pre_l, pre_r, prefill));
  free(pre_l);
  free(pre_r);

  float *push_l = (float *)malloc(2048u * sizeof(float));
  float *push_r = (float *)malloc(2048u * sizeof(float));
  float *pull_out = (float *)malloc(2048u * 2u * sizeof(float));
  ASSERT_TRUE(push_l && push_r && pull_out);
  double in_acc = 0.0;
  double out_acc = 0.0;
  const double frame_hz = 60.0;
  uint64_t sample_idx = 0;

  for (int frame = 0; frame < 10000; frame++) {
    in_acc += (in_rate * (1.0 + skew)) / frame_hz;
    int push_n = (int)floor(in_acc);
    in_acc -= (double)push_n;
    ASSERT_TRUE(push_n <= 2048);

    for (int i = 0; i < push_n; i++) {
      float v = sinf((float)(2.0 * M_PI * 440.0 * (double)(sample_idx + (uint64_t)i) / in_rate)) * 0.5f;
      push_l[i] = v;
      push_r[i] = -v;
    }
    sample_idx += (uint64_t)push_n;
    ASSERT_TRUE(dp_audio_push(&audio, push_l, push_r, push_n));

    out_acc += out_rate / frame_hz;
    int pull_n = (int)floor(out_acc);
    out_acc -= (double)pull_n;
    ASSERT_TRUE(pull_n <= 2048);
    ASSERT_TRUE(dp_audio_pull(&audio, pull_out, pull_n) == pull_n);

    dp_audio_get_stats(&audio, &st);
    ASSERT_TRUE(fabs(st.rate_adjust) <= 0.005 + 1e-12);
  }

  free(push_l);
  free(push_r);
  free(pull_out);

  dp_audio_get_stats(&audio, &st);
  ASSERT_TRUE(st.underruns == 0u);
  ASSERT_TRUE(st.overruns == 0u);
  ASSERT_TRUE(fabs(st.rate_adjust - skew) < 0.0005);

  double fill_ms = ((double)st.queued_frames * 1000.0) / in_rate;
  double pre_pull_ms = fill_ms + ((double)out_rate / frame_hz) * (1000.0 / out_rate);
  if (fabs(skew) <= 0.0046) {
    ASSERT_TRUE(pre_pull_ms >= 42.0 && pre_pull_ms <= 62.0);
    ASSERT_TRUE(fill_ms >= 25.0 && fill_ms <= 60.0);
  } else {
    ASSERT_TRUE(pre_pull_ms >= 25.0 && pre_pull_ms <= 85.0);
    ASSERT_TRUE(fill_ms >= 15.0 && fill_ms <= 70.0);
  }

  dp_audio_free(&audio);
  return 0;
}

static int test_clock_skew_soak(void) {
  ASSERT_TRUE(run_clock_skew_soak(48000.0, 48000.0, 0.0045) == 0);
  ASSERT_TRUE(run_clock_skew_soak(48000.0, 48000.0, -0.0045) == 0);
  ASSERT_TRUE(run_clock_skew_soak(32768.0, 48000.0, 0.0045) == 0);
  ASSERT_TRUE(run_clock_skew_soak(32768.0, 48000.0, -0.0045) == 0);
  ASSERT_TRUE(run_clock_skew_soak(48000.0, 48000.0, 0.0050) == 0);
  ASSERT_TRUE(run_clock_skew_soak(48000.0, 48000.0, -0.0050) == 0);
  return 0;
}

typedef struct spsc_thread_ctx {
  dp_audio *audio;
  _Atomic int done;
  int pull_errors;
} spsc_thread_ctx;

static void short_pause(void) {
#ifdef _WIN32
  Sleep(1);
#else
  struct timespec ts = {0, 100000L}; /* 0.1 ms */
  nanosleep(&ts, NULL);
#endif
}

static int run_consumer_loop(spsc_thread_ctx *ctx) {
  float out[256 * 2];

  while (!atomic_load_explicit(&ctx->done, memory_order_acquire)) {
    if (dp_audio_pull(ctx->audio, out, 256) != 256) {
      ctx->pull_errors++;
      break;
    }
    for (int i = 0; i < 256 * 2; i++) {
      if (!isfinite(out[i])) {
        ctx->pull_errors++;
        break;
      }
    }
    short_pause();
  }
  return 0;
}

#ifdef _WIN32
static DWORD WINAPI consumer_thread_fn(LPVOID arg) {
  run_consumer_loop((spsc_thread_ctx *)arg);
  return 0;
}
#else
static void *consumer_thread_fn(void *arg) {
  run_consumer_loop((spsc_thread_ctx *)arg);
  return NULL;
}
#endif

static int test_pthread_spsc_concurrency(void) {
  dp_audio audio;
  ASSERT_TRUE(dp_audio_init(&audio, 48000.0, 48000.0));

  spsc_thread_ctx ctx;
  ctx.audio = &audio;
  atomic_init(&ctx.done, 0);
  ctx.pull_errors = 0;

#ifdef _WIN32
  HANDLE thr = CreateThread(NULL, 0, consumer_thread_fn, &ctx, 0, NULL);
  ASSERT_TRUE(thr != NULL);
#else
  pthread_t thr;
  ASSERT_TRUE(pthread_create(&thr, NULL, consumer_thread_fn, &ctx) == 0);
#endif

  float l[256];
  float r[256];
  for (int i = 0; i < 256; i++) {
    l[i] = 0.4f;
    r[i] = -0.4f;
  }

  for (int iter = 0; iter < 120; iter++) {
    dp_audio_push(&audio, l, r, 256);
    if (iter == 40) dp_audio_set_volume(&audio, 0.5f);
    if (iter == 60) dp_audio_set_muted(&audio, 1);
    if (iter == 80) dp_audio_set_muted(&audio, 0);
    dp_audio_stats st;
    dp_audio_get_stats(&audio, &st);
    ASSERT_TRUE(st.capacity_frames >= 48000u);
    short_pause();
  }

  atomic_store_explicit(&ctx.done, 1, memory_order_release);
#ifdef _WIN32
  ASSERT_TRUE(WaitForSingleObject(thr, INFINITE) == WAIT_OBJECT_0);
  CloseHandle(thr);
#else
  ASSERT_TRUE(pthread_join(thr, NULL) == 0);
#endif
  ASSERT_TRUE(ctx.pull_errors == 0);

  dp_audio_free(&audio);
  return 0;
}

int main(void) {
  if (test_passthrough_1to1() != 0) return 1;
  if (test_resampling_rates() != 0) return 1;
  if (test_underrun_and_recovery() != 0) return 1;
  if (test_overrun_cap() != 0) return 1;
  if (test_volume_and_mute() != 0) return 1;
  if (test_fade_clear_overrun_xfade_and_start_hold() != 0) return 1;
  if (test_clock_skew_soak() != 0) return 1;
  if (test_pthread_spsc_concurrency() != 0) return 1;
  printf("audio tests passed\n");
  return 0;
}

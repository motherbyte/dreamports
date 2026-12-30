/*
 * Lock-free pull-based stereo audio ring buffer, 4-point Hermite resampler,
 * click-free gain/clear/overrun smoothing, and bounded dynamic rate controller
 * for the Dreamports native launcher.
 *
 * SPDX-License-Identifier: MIT
 */

#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DP_AUDIO_TARGET_SECONDS 0.050
#define DP_AUDIO_OVERRUN_SECONDS 0.200
#define DP_AUDIO_MAX_SKEW 0.005

static uint32_t pack_f32(float v) {
  uint32_t bits = 0;
  memcpy(&bits, &v, sizeof(bits));
  return bits;
}

static float unpack_f32(uint32_t bits) {
  float v = 0.0f;
  memcpy(&v, &bits, sizeof(v));
  return v;
}

static uint64_t pack_f64(double v) {
  uint64_t bits = 0;
  memcpy(&bits, &v, sizeof(bits));
  return bits;
}

static double unpack_f64(uint64_t bits) {
  double v = 0.0;
  memcpy(&v, &bits, sizeof(v));
  return v;
}

static uint64_t next_pow2_u64(uint64_t v) {
  uint64_t p = 1;
  while (p < v && p < (UINT64_C(1) << 62)) p <<= 1;
  return p;
}

/* 4-point cubic Hermite (Catmull-Rom) interpolation for smooth non-unity resampling. */
static float hermite4(float ym1, float y0, float y1, float y2, float t) {
  float c0 = y0;
  float c1 = 0.5f * (y1 - ym1);
  float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
  float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
  return ((c3 * t + c2) * t + c1) * t + c0;
}

int dp_audio_init(dp_audio *audio, double in_rate, double out_rate) {
  if (!audio) return 0;
  memset(audio, 0, sizeof(*audio));

  if (!(in_rate > 0.0) || !isfinite(in_rate)) in_rate = 48000.0;
  if (!(out_rate > 0.0) || !isfinite(out_rate)) out_rate = in_rate;

  uint64_t target = (uint64_t)llround(in_rate * DP_AUDIO_TARGET_SECONDS);
  if (target < 128) target = 128;

  uint64_t overrun = (uint64_t)ceil(in_rate * DP_AUDIO_OVERRUN_SECONDS);
  if (overrun < target * 2u) overrun = target * 2u;

  uint64_t min_cap = overrun * 4u;
  uint64_t one_sec = (uint64_t)ceil(in_rate);
  if (one_sec > min_cap) min_cap = one_sec;
  if (min_cap < 4096u) min_cap = 4096u;

  uint64_t cap = next_pow2_u64(min_cap);
  float *ring = (float *)calloc((size_t)(cap * 2u), sizeof(float));
  if (!ring) return 0;

  audio->in_rate = in_rate;
  audio->out_rate = out_rate;
  audio->capacity = cap;
  audio->mask = cap - 1u;
  audio->target_frames = target;
  audio->overrun_frames = overrun;
  audio->ring = ring;

  audio->fade_coeff = expf(-1.0f / (0.005f * (float)out_rate));
  audio->recovery_len = (int)(0.002 * out_rate);
  if (audio->recovery_len < 32) audio->recovery_len = 32;
  if (audio->recovery_len > 256) audio->recovery_len = 256;

  audio->gain_ramp_len = (int)llround(0.005 * out_rate);
  if (audio->gain_ramp_len < 16) audio->gain_ramp_len = 16;
  if (audio->gain_ramp_len > 1024) audio->gain_ramp_len = 1024;
  audio->cur_gain = 1.0f;
  audio->ramp_target_gain = 1.0f;
  audio->gain_ready = 0;

  audio->xfade_len = audio->recovery_len;
  audio->clear_fade_len = audio->gain_ramp_len;

  atomic_init(&audio->write_idx, 0u);
  atomic_init(&audio->read_idx, 0u);
  atomic_init(&audio->volume_bits, pack_f32(1.0f));
  atomic_init(&audio->muted, 0);
  atomic_init(&audio->underruns, 0u);
  atomic_init(&audio->overruns, 0u);
  atomic_init(&audio->rate_adjust_bits, pack_f64(0.0));
  atomic_init(&audio->clear_gen, 0u);
  atomic_init(&audio->clear_target_idx, 0u);
  atomic_init(&audio->start_hold, 0);
  return 1;
}

void dp_audio_free(dp_audio *audio) {
  if (!audio) return;
  free(audio->ring);
  memset(audio, 0, sizeof(*audio));
}

void dp_audio_reset(dp_audio *audio) {
  if (!audio) return;
  atomic_store_explicit(&audio->write_idx, 0u, memory_order_relaxed);
  atomic_store_explicit(&audio->read_idx, 0u, memory_order_relaxed);
  atomic_store_explicit(&audio->underruns, 0u, memory_order_relaxed);
  atomic_store_explicit(&audio->overruns, 0u, memory_order_relaxed);
  atomic_store_explicit(&audio->rate_adjust_bits, pack_f64(0.0), memory_order_relaxed);
  atomic_store_explicit(&audio->clear_gen, 0u, memory_order_relaxed);
  atomic_store_explicit(&audio->clear_target_idx, 0u, memory_order_relaxed);
  audio->phase = 0.0;
  audio->smoothed_err = 0.0;
  audio->integral = 0.0;
  audio->last_l = 0.0f;
  audio->last_r = 0.0f;
  audio->prev_l = 0.0f;
  audio->prev_r = 0.0f;
  audio->has_prev = 0;
  audio->has_played = 0;
  audio->in_underrun = 0;
  audio->recovery_pos = 0;
  audio->xfade_pos = 0;
  audio->seen_clear_gen = 0u;
  audio->clear_fade_pos = 0;
  audio->waiting_start = atomic_load_explicit(&audio->start_hold, memory_order_relaxed) ? 1 : 0;
  audio->start_hold_waited = 0u;
  audio->gain_ready = 0;
  audio->gain_ramp_rem = 0;
}

void dp_audio_fade_clear(dp_audio *audio) {
  if (!audio || !audio->ring) return;
  uint64_t snap_w = atomic_load_explicit(&audio->write_idx, memory_order_relaxed);
  atomic_store_explicit(&audio->clear_target_idx, snap_w, memory_order_release);
  atomic_fetch_add_explicit(&audio->clear_gen, 1u, memory_order_release);
}

void dp_audio_set_start_hold(dp_audio *audio, int enabled) {
  if (!audio) return;
  atomic_store_explicit(&audio->start_hold, enabled ? 1 : 0, memory_order_release);
}

int dp_audio_prefill_silence(dp_audio *audio, int frames) {
  if (!audio || !audio->ring) return 0;
  uint64_t want = frames > 0 ? (uint64_t)frames : (audio->target_frames / 2u);
  if (want == 0u) return 1;
  float zeros[256];
  memset(zeros, 0, sizeof zeros);
  int all_ok = 1;
  while (want > 0u) {
    int n = want > 256u ? 256 : (int)want;
    if (!dp_audio_push(audio, zeros, zeros, n)) all_ok = 0;
    want -= (uint64_t)n;
  }
  return all_ok;
}

int dp_audio_push(dp_audio *audio, const float *left, const float *right, int frames) {
  if (!audio || !audio->ring || frames < 0) return 0;
  if (frames == 0) return 1;
  if (!left || !right) return 0;

  uint64_t r = atomic_load_explicit(&audio->read_idx, memory_order_acquire);
  uint64_t w = atomic_load_explicit(&audio->write_idx, memory_order_relaxed);
  uint64_t queued = w - r;
  uint64_t space = queued < audio->capacity ? audio->capacity - queued : 0u;
  uint64_t n = (uint64_t)frames;
  int full_fit = 1;

  if (n > space) {
    n = space;
    full_fit = 0;
    atomic_fetch_add_explicit(&audio->overruns, 1u, memory_order_relaxed);
  }

  for (uint64_t i = 0; i < n; i++) {
    uint64_t slot = ((w + i) & audio->mask) * 2u;
    audio->ring[slot] = left[i];
    audio->ring[slot + 1u] = right[i];
  }

  atomic_store_explicit(&audio->write_idx, w + n, memory_order_release);
  return full_fit;
}

static float step_gain(dp_audio *audio) {
  if (audio->gain_ramp_rem > 0) {
    audio->cur_gain += audio->gain_step;
    audio->gain_ramp_rem--;
    if (audio->gain_ramp_rem == 0) audio->cur_gain = audio->ramp_target_gain;
  }
  return audio->cur_gain;
}

int dp_audio_pull(dp_audio *audio, float *interleaved_out, int out_frames) {
  if (!audio || !audio->ring || !interleaved_out || out_frames < 0) return 0;
  if (out_frames == 0) return 0;

  uint64_t w = atomic_load_explicit(&audio->write_idx, memory_order_acquire);
  uint64_t r = atomic_load_explicit(&audio->read_idx, memory_order_relaxed);
  uint64_t avail = w - r;

  int muted = atomic_load_explicit(&audio->muted, memory_order_relaxed);
  float target_gain = muted ? 0.0f : unpack_f32(atomic_load_explicit(&audio->volume_bits, memory_order_relaxed));
  if (!audio->gain_ready) {
    audio->cur_gain = target_gain;
    audio->ramp_target_gain = target_gain;
    audio->gain_ramp_rem = 0;
    audio->gain_step = 0.0f;
    audio->gain_ready = 1;
  } else if (target_gain != audio->ramp_target_gain) {
    audio->ramp_target_gain = target_gain;
    audio->gain_ramp_rem = audio->gain_ramp_len;
    audio->gain_step = (target_gain - audio->cur_gain) / (float)audio->gain_ramp_len;
  }

  /* Process any lock-free clear-fade request from the producer thread. */
  uint64_t cgen = atomic_load_explicit(&audio->clear_gen, memory_order_acquire);
  if (cgen != audio->seen_clear_gen) {
    audio->seen_clear_gen = cgen;
    uint64_t ctarget = atomic_load_explicit(&audio->clear_target_idx, memory_order_acquire);
    if (ctarget > r) {
      r = ctarget <= w ? ctarget : w;
      avail = w - r;
    }
    audio->phase = 0.0;
    audio->smoothed_err = 0.0;
    audio->integral = 0.0;
    audio->has_prev = 0;
    audio->in_underrun = 0;
    audio->recovery_pos = 0;
    audio->xfade_pos = 0;
    if (audio->has_played && (fabsf(audio->last_l) > 1e-6f || fabsf(audio->last_r) > 1e-6f)) {
      if (avail > 0u) {
        audio->xfade_l = audio->last_l;
        audio->xfade_r = audio->last_r;
        audio->xfade_pos = audio->xfade_len;
      } else {
        audio->clear_fade_pos = audio->clear_fade_len;
      }
    } else {
      audio->clear_fade_pos = 0;
    }
    if (avail == 0u) {
      audio->has_played = 0;
      if (atomic_load_explicit(&audio->start_hold, memory_order_acquire)) {
        audio->waiting_start = 1;
        audio->start_hold_waited = 0u;
      }
    }
  }

  /* Optional startup/resume muted hold until ring accumulates target_frames/2. */
  int hold_enabled = atomic_load_explicit(&audio->start_hold, memory_order_acquire);
  if (hold_enabled && !audio->has_played && !audio->waiting_start && avail < audio->target_frames / 2u) {
    audio->waiting_start = 1;
    audio->start_hold_waited = 0u;
  }
  if (!hold_enabled && audio->waiting_start) {
    audio->waiting_start = 0;
    audio->start_hold_waited = 0u;
  }
  if (audio->waiting_start) {
    uint64_t ready_mark = audio->target_frames / 2u;
    if (avail >= ready_mark) {
      audio->waiting_start = 0;
      audio->start_hold_waited = 0u;
    } else if (avail > 0u) {
      audio->start_hold_waited += (uint64_t)out_frames;
      if (audio->start_hold_waited >= audio->target_frames) {
        audio->waiting_start = 0;
        audio->start_hold_waited = 0u;
      }
    } else {
      audio->start_hold_waited = 0u;
    }
  }

  if (audio->waiting_start) {
    atomic_store_explicit(&audio->rate_adjust_bits, pack_f64(0.0), memory_order_relaxed);
    for (int i = 0; i < out_frames; i++) {
      float l = 0.0f;
      float r_samp = 0.0f;
      if (audio->clear_fade_pos > 0) {
        audio->clear_fade_pos--;
        float ramp = (float)audio->clear_fade_pos / (float)audio->clear_fade_len;
        l = audio->last_l * ramp;
        r_samp = audio->last_r * ramp;
        if (audio->clear_fade_pos == 0) {
          audio->last_l = 0.0f;
          audio->last_r = 0.0f;
        }
      }
      float g = step_gain(audio);
      interleaved_out[i * 2] = l * g;
      interleaved_out[i * 2 + 1] = r_samp * g;
    }
    atomic_store_explicit(&audio->read_idx, r, memory_order_release);
    return out_frames;
  }

  if (avail > audio->overrun_frames) {
    uint64_t drop = avail - audio->target_frames;
    r += drop;
    avail = audio->target_frames;
    audio->phase = 0.0;
    audio->smoothed_err = 0.0;
    audio->integral = 0.0;
    audio->in_underrun = 0;
    audio->recovery_pos = 0;
    audio->has_prev = 0;
    if (audio->has_played) {
      audio->xfade_l = audio->last_l;
      audio->xfade_r = audio->last_r;
      audio->xfade_pos = audio->xfade_len;
    }
    atomic_fetch_add_explicit(&audio->overruns, 1u, memory_order_relaxed);
  }

  double rate_adjust = 0.0;
  if (avail > 0u) {
    double dt = (double)out_frames / audio->out_rate;
    if (dt > 0.1) dt = 0.1;

    double target = (double)audio->target_frames;
    double err = ((double)avail - target) / target;
    if (err > 1.0) err = 1.0;
    if (err < -1.0) err = -1.0;

    double alpha = dt / (0.25 + dt);
    audio->smoothed_err += alpha * (err - audio->smoothed_err);

    const double kp = 0.04;
    const double ki = 0.008;
    double prop = kp * audio->smoothed_err;
    double raw = prop + audio->integral;
    int sat_pos = (raw >= DP_AUDIO_MAX_SKEW && audio->smoothed_err > 0.0);
    int sat_neg = (raw <= -DP_AUDIO_MAX_SKEW && audio->smoothed_err < 0.0);
    if (!sat_pos && !sat_neg) {
      audio->integral += ki * audio->smoothed_err * dt;
      if (audio->integral > DP_AUDIO_MAX_SKEW) audio->integral = DP_AUDIO_MAX_SKEW;
      if (audio->integral < -DP_AUDIO_MAX_SKEW) audio->integral = -DP_AUDIO_MAX_SKEW;
    }

    rate_adjust = prop + audio->integral;
    if (rate_adjust > DP_AUDIO_MAX_SKEW) rate_adjust = DP_AUDIO_MAX_SKEW;
    if (rate_adjust < -DP_AUDIO_MAX_SKEW) rate_adjust = -DP_AUDIO_MAX_SKEW;
  } else {
    rate_adjust = audio->integral;
    if (rate_adjust > DP_AUDIO_MAX_SKEW) rate_adjust = DP_AUDIO_MAX_SKEW;
    if (rate_adjust < -DP_AUDIO_MAX_SKEW) rate_adjust = -DP_AUDIO_MAX_SKEW;
  }
  atomic_store_explicit(&audio->rate_adjust_bits, pack_f64(rate_adjust), memory_order_relaxed);

  double step = (audio->in_rate * (1.0 + rate_adjust)) / audio->out_rate;
  if (!(step > 0.0)) step = 1.0;

  for (int i = 0; i < out_frames; i++) {
    float l = 0.0f;
    float r_samp = 0.0f;

    if (avail > 0u) {
      if (audio->clear_fade_pos > 0) {
        audio->xfade_l = audio->last_l * ((float)audio->clear_fade_pos / (float)audio->clear_fade_len);
        audio->xfade_r = audio->last_r * ((float)audio->clear_fade_pos / (float)audio->clear_fade_len);
        audio->xfade_pos = audio->xfade_len;
        audio->clear_fade_pos = 0;
      }
      if (audio->in_underrun) {
        audio->in_underrun = 0;
        if (audio->has_played) audio->recovery_pos = audio->recovery_len;
      }

      uint64_t idx0 = (r & audio->mask) * 2u;
      float s0_l = audio->ring[idx0];
      float s0_r = audio->ring[idx0 + 1u];

      if (avail >= 2u && audio->phase > 0.0) {
        float sm1_l = audio->has_prev ? audio->prev_l : s0_l;
        float sm1_r = audio->has_prev ? audio->prev_r : s0_r;
        uint64_t idx1 = ((r + 1u) & audio->mask) * 2u;
        float s1_l = audio->ring[idx1];
        float s1_r = audio->ring[idx1 + 1u];
        float s2_l = s1_l;
        float s2_r = s1_r;
        if (avail >= 3u) {
          uint64_t idx2 = ((r + 2u) & audio->mask) * 2u;
          s2_l = audio->ring[idx2];
          s2_r = audio->ring[idx2 + 1u];
        }
        float frac = (float)audio->phase;
        l = hermite4(sm1_l, s0_l, s1_l, s2_l, frac);
        r_samp = hermite4(sm1_r, s0_r, s1_r, s2_r, frac);
      } else {
        l = s0_l;
        r_samp = s0_r;
      }

      if (audio->xfade_pos > 0) {
        float t = (float)(audio->xfade_len - audio->xfade_pos + 1) / (float)audio->xfade_len;
        l = audio->xfade_l * (1.0f - t) + l * t;
        r_samp = audio->xfade_r * (1.0f - t) + r_samp * t;
        audio->xfade_pos--;
      }

      if (audio->recovery_pos > 0) {
        float ramp = (float)(audio->recovery_len - audio->recovery_pos + 1) / (float)audio->recovery_len;
        l *= ramp;
        r_samp *= ramp;
        audio->recovery_pos--;
      }

      audio->last_l = l;
      audio->last_r = r_samp;
      audio->has_played = 1;

      audio->phase += step;
      while (audio->phase >= 1.0 && avail > 0u) {
        uint64_t adv = (r & audio->mask) * 2u;
        audio->prev_l = audio->ring[adv];
        audio->prev_r = audio->ring[adv + 1u];
        audio->has_prev = 1;
        audio->phase -= 1.0;
        r++;
        avail--;
      }
      if (avail == 0u) audio->phase = 0.0;
    } else if (audio->clear_fade_pos > 0) {
      audio->clear_fade_pos--;
      float ramp = (float)audio->clear_fade_pos / (float)audio->clear_fade_len;
      l = audio->last_l * ramp;
      r_samp = audio->last_r * ramp;
      if (audio->clear_fade_pos == 0) {
        audio->last_l = 0.0f;
        audio->last_r = 0.0f;
      }
    } else {
      if (!audio->in_underrun) {
        audio->in_underrun = 1;
        atomic_fetch_add_explicit(&audio->underruns, 1u, memory_order_relaxed);
      }
      if (audio->has_played) {
        audio->last_l *= audio->fade_coeff;
        audio->last_r *= audio->fade_coeff;
        if (fabsf(audio->last_l) < 1e-6f) audio->last_l = 0.0f;
        if (fabsf(audio->last_r) < 1e-6f) audio->last_r = 0.0f;
        l = audio->last_l;
        r_samp = audio->last_r;
      } else {
        l = 0.0f;
        r_samp = 0.0f;
      }
    }

    float g = step_gain(audio);
    interleaved_out[i * 2] = l * g;
    interleaved_out[i * 2 + 1] = r_samp * g;
  }

  atomic_store_explicit(&audio->read_idx, r, memory_order_release);
  return out_frames;
}

void dp_audio_set_volume(dp_audio *audio, float volume) {
  if (!audio) return;
  if (!(volume >= 0.0f) || !isfinite(volume)) volume = 0.0f;
  if (volume > 2.0f) volume = 2.0f;
  atomic_store_explicit(&audio->volume_bits, pack_f32(volume), memory_order_relaxed);
}

void dp_audio_set_muted(dp_audio *audio, int muted) {
  if (!audio) return;
  atomic_store_explicit(&audio->muted, muted ? 1 : 0, memory_order_relaxed);
}

void dp_audio_get_stats(const dp_audio *audio, dp_audio_stats *out) {
  if (!audio || !out) return;
  uint64_t w = atomic_load_explicit(&audio->write_idx, memory_order_acquire);
  uint64_t r = atomic_load_explicit(&audio->read_idx, memory_order_acquire);
  uint64_t cgen = atomic_load_explicit(&audio->clear_gen, memory_order_acquire);
  if (cgen != audio->seen_clear_gen) {
    uint64_t ctarget = atomic_load_explicit(&audio->clear_target_idx, memory_order_acquire);
    if (ctarget > r) r = ctarget <= w ? ctarget : w;
  }
  out->queued_frames = w >= r ? (w - r) : 0u;
  out->capacity_frames = audio->capacity;
  out->target_frames = audio->target_frames;
  out->overrun_frames = audio->overrun_frames;
  out->underruns = atomic_load_explicit(&audio->underruns, memory_order_relaxed);
  out->overruns = atomic_load_explicit(&audio->overruns, memory_order_relaxed);
  out->rate_adjust = unpack_f64(atomic_load_explicit(&audio->rate_adjust_bits, memory_order_relaxed));
  out->in_rate = audio->in_rate;
  out->out_rate = audio->out_rate;
  out->volume = unpack_f32(atomic_load_explicit(&audio->volume_bits, memory_order_relaxed));
  out->muted = atomic_load_explicit(&audio->muted, memory_order_relaxed);
}

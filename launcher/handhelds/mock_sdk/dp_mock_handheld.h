/*
 * Shared desktop mock SDK state for testing launcher/host/{vita,psp,3ds}.c
 * cleanly with zero real handheld SDK packages installed locally.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_MOCK_HANDHELD_H
#define DREAMPORTS_MOCK_HANDHELD_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp_mock_hh_state {
  const char *data_dir_override;
  const char *fallback_dir_override;
  int max_frames;
  int frames_rendered;
  uint32_t held_buttons_sequence[256];
  uint8_t touch_down_sequence[256];
  int16_t touch_x_sequence[256];
  int16_t touch_y_sequence[256];
  uint8_t lx_sequence[256];
  uint8_t ly_sequence[256];
  int16_t circle_dx_sequence[256];
  int16_t circle_dy_sequence[256];
  int seq_len;

  /* Captured Vita/PSP RGBA8888 output */
  uint32_t *last_fb_rgba;
  size_t last_fb_cap;
  int last_fb_w;
  int last_fb_h;
  int last_fb_pitch;

  /* Captured 3DS rotated BGR8 output */
  uint8_t top_bgr8[400 * 240 * 3];
  uint8_t bot_bgr8[320 * 240 * 3];
  int top_updated;
  int bot_updated;

  /* Captured stereo PCM16 audio frames */
  int16_t *audio_samples;
  size_t audio_frames;
  size_t audio_cap;
  int audio_rate;
  int psp_clock_mhz;
} dp_mock_hh_state;

dp_mock_hh_state *dp_mock_hh_get(void);
void dp_mock_hh_reset(int max_frames);
void dp_mock_hh_capture_fb(const uint32_t *src, int w, int h, int pitch);
void dp_mock_hh_push_audio(const int16_t *stereo, int frames);

#ifdef __cplusplus
}
#endif

#endif

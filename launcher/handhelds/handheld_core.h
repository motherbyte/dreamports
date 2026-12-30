/*
 * Shared pure-C11 handheld host core for single-game builds on PS Vita, PSP,
 * and Nintendo 3DS, starting with the Game Boy Advance and NES kits.
 * Zero SDK headers; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_HANDHELD_CORE_H
#define DREAMPORTS_LAUNCHER_HANDHELD_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "achievements.h"
#include "module.h"

#ifndef DP_HH_CONSOLE_GBA
#define DP_HH_CONSOLE_GBA 1
#endif
#ifndef DP_HH_CONSOLE_ID
#define DP_HH_CONSOLE_ID gba
#endif
#ifndef DP_HH_EXT
#define DP_HH_EXT gba
#endif
#ifndef DP_HH_SOUND_RATE
#define DP_HH_SOUND_RATE 48000
#endif
#define DP_HH_STR_(v) #v
#define DP_HH_STR(v) DP_HH_STR_(v)

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_handheld_target {
  DP_HH_VITA = 0,
  DP_HH_PSP = 1,
  DP_HH_3DS = 2
} dp_handheld_target;

typedef enum dp_handheld_phase {
  DP_HH_PHASE_SETUP = 0,
  DP_HH_PHASE_PLAY = 1,
  DP_HH_PHASE_PAUSE = 2
} dp_handheld_phase;

typedef struct dp_handheld_config {
  const dp_module_info *info;
  dp_handheld_target target;
  const char *data_dir;
  const char *fallback_dir;
  const char *display_folder;
  int audio_rate;
  int has_extra_set;
  void (*extra_set_fn)(uint32_t index, int32_t enabled);
} dp_handheld_config;

/* Neutral buttons every host maps from its SDK; the core maps them to the console's own order. */
enum dp_handheld_button {
  DP_HH_BTN_A = 1u << 0,
  DP_HH_BTN_B = 1u << 1,
  DP_HH_BTN_L = 1u << 2,
  DP_HH_BTN_R = 1u << 3,
  DP_HH_BTN_SELECT = 1u << 4,
  DP_HH_BTN_START = 1u << 5,
  DP_HH_BTN_UP = 1u << 6,
  DP_HH_BTN_DOWN = 1u << 7,
  DP_HH_BTN_LEFT = 1u << 8,
  DP_HH_BTN_RIGHT = 1u << 9
};

typedef struct dp_handheld_input {
  uint32_t buttons;     /* bitmask of dp_handheld_button neutral bits */
  int menu_chord;       /* non-zero while L+R+Select+Start are all held */
  int ui_up;
  int ui_down;
  int ui_left;
  int ui_right;
  int ui_accept;
  int ui_back;
  int touch_down;
  int touch_x; /* 0..319 on 3DS bottom screen */
  int touch_y; /* 0..239 on 3DS bottom screen */
} dp_handheld_input;

typedef struct dp_handheld_state dp_handheld_state;

/** Creates heap-backed handheld runtime state cleanly without bundling any ROM. */
dp_handheld_state *dp_handheld_create(const dp_handheld_config *cfg);

/** Releases handheld runtime state cleanly. */
void dp_handheld_destroy(dp_handheld_state *hh);

/** Current handheld phase (`DP_HH_PHASE_SETUP`, `_PLAY`, or `_PAUSE`). */
dp_handheld_phase dp_handheld_get_phase(const dp_handheld_state *hh);

/** Current scaling preference (`1` = integer whole multiples, `0` = aspect fit). */
int dp_handheld_get_integer_scale(const dp_handheld_state *hh);

/** Sets integer scaling (`1`) or aspect fit (`0`) cleanly. */
void dp_handheld_set_integer_scale(dp_handheld_state *hh, int integer_scale);

/** Total verified saves committed during gameplay. */
uint32_t dp_handheld_saves_count(const dp_handheld_state *hh);

/** Total declared and earned achievements for this game. */
void dp_handheld_trophy_counts(const dp_handheld_state *hh, uint32_t *out_earned, uint32_t *out_total);

/** Last setup or runtime status message (for tests and diagnostics). */
const char *dp_handheld_status_text(const dp_handheld_state *hh);

/** Advances one frame (copy scan/verification, console step/sound, or setup/pause UI). Returns 0 when user exits cleanly. */
int dp_handheld_step(dp_handheld_state *hh, const dp_handheld_input *in);

/** Latest RGBA8888 (R in low byte) video image (game framebuffer in PLAY, UI screen otherwise). */
const uint32_t *dp_handheld_video_rgba(const dp_handheld_state *hh, int *out_w, int *out_h);

/** Number of queued stereo PCM16 frames currently ready for hardware audio output. */
int dp_handheld_audio_available(const dp_handheld_state *hh);

/** Drains `want_frames` interleaved stereo PCM16 samples into `out_stereo`, padding silence on underrun. Returns frames drained. */
int dp_handheld_sound_pcm16(dp_handheld_state *hh, int16_t *out_stereo, int want_frames);

/** Nearest-neighbor integer or aspect-preserving blitter into RGBA8888 target (stride in pixels). */
void dp_handheld_blit_rgba8888(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dst_stride_pixels,
  int integer_scale
);

/** The same blitter, clearing letterbox borders only when `clear_borders` is non-zero. */
void dp_handheld_blit_rgba8888_ex(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint32_t *dst,
  int dst_w,
  int dst_h,
  int dst_stride_pixels,
  int integer_scale,
  int clear_borders
);

/** Nearest-neighbor rotated BGR8 blitter for Nintendo 3DS top screen (`240x400` column-major hardware layout). */
void dp_handheld_blit_3ds_top_bgr8(
  const uint32_t *src,
  int src_w,
  int src_h,
  uint8_t *dst_bgr8,
  int integer_scale
);

/** Renders Nintendo 3DS bottom status/extras/scale/trophies panel into rotated `240x320` BGR8 buffer. */
void dp_handheld_render_3ds_bottom_bgr8(dp_handheld_state *hh, uint8_t *dst_bgr8);

#ifdef __cplusplus
}
#endif

#endif

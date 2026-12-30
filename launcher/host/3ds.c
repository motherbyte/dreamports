/*
 * Nintendo 3DS host backend for single-game Dreamports GBA and NES builds.
 * Drives dual-screen GSP BGR8 framebuffers (400x240 top, 320x240 bottom touch
 * status/extras/scaling panel), Circle Pad + D-pad inputs, and 32768 Hz stereo
 * NDSP audio with silent fallback when DSP firmware is unavailable.
 *
 * SPDX-License-Identifier: MIT
 */

#include "handhelds/handheld_core.h"

#include <3ds.h>
#include <stdio.h>
#include <string.h>

#define CTR_AUDIO_RATE 32768
#define CTR_AUDIO_GRAIN 546
#define CTR_WAVE_BUFS 4
#define CTR_AUDIO_TARGET (CTR_AUDIO_GRAIN * 2)

/* Bounded +-0.5% proportional rate control to match 3DS ~59.83 Hz LCD vblank to NDSP audio output. */
static float ctr_drc_rate(int avail) {
  float err = (float)(avail - CTR_AUDIO_TARGET) / (float)CTR_AUDIO_TARGET;
  if (err > 1.0f) err = 1.0f;
  if (err < -1.0f) err = -1.0f;
  float skew = err * 0.005f;
  return (float)CTR_AUDIO_RATE * (1.0f + skew);
}

static uint32_t map_3ds_buttons(u32 k_held, const circlePosition *cpad) {
  uint32_t b = 0u;
  if (k_held & (KEY_A | KEY_X)) b |= DP_HH_BTN_A;
  if (k_held & (KEY_B | KEY_Y)) b |= DP_HH_BTN_B;
  if (k_held & KEY_SELECT) b |= DP_HH_BTN_SELECT;
  if (k_held & KEY_START) b |= DP_HH_BTN_START;
  if (k_held & KEY_DRIGHT) b |= DP_HH_BTN_RIGHT;
  if (k_held & KEY_DLEFT) b |= DP_HH_BTN_LEFT;
  if (k_held & KEY_DUP) b |= DP_HH_BTN_UP;
  if (k_held & KEY_DDOWN) b |= DP_HH_BTN_DOWN;
  if (k_held & KEY_R) b |= DP_HH_BTN_R;
  if (k_held & KEY_L) b |= DP_HH_BTN_L;
  if (cpad->dx > 40) b |= DP_HH_BTN_RIGHT;
  if (cpad->dx < -40) b |= DP_HH_BTN_LEFT;
  if (cpad->dy > 40) b |= DP_HH_BTN_UP;
  if (cpad->dy < -40) b |= DP_HH_BTN_DOWN;
  return b;
}

int dp_handheld_main_3ds(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t)) {
  if (!info) return 1;

  const char *gid = (info->game_id && info->game_id[0]) ? info->game_id : "game";
  char data_dir[256];
  char disp_dir[256];
  snprintf(disp_dir, sizeof disp_dir, "sdmc:/3ds/dreamports/%.64s", gid);
#if defined(DP_HANDHELD_MOCK)
  dp_mock_hh_state *mock = dp_mock_hh_get();
  if (mock->data_dir_override && mock->data_dir_override[0]) {
    snprintf(data_dir, sizeof data_dir, "%s", mock->data_dir_override);
  } else {
    snprintf(data_dir, sizeof data_dir, "%s", disp_dir);
  }
#else
  snprintf(data_dir, sizeof data_dir, "%s", disp_dir);
#endif

  gfxInitDefault();
  gfxSetDoubleBuffering(GFX_TOP, true);
  gfxSetDoubleBuffering(GFX_BOTTOM, true);

  bool has_dsp = (ndspInit() == 0);
  int16_t *audio_buf_mem = NULL;
  ndspWaveBuf wave_buf[CTR_WAVE_BUFS];
  memset(wave_buf, 0, sizeof wave_buf);
  float last_dsp_rate = (float)CTR_AUDIO_RATE;
  if (has_dsp) {
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, last_dsp_rate);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    audio_buf_mem = (int16_t *)linearAlloc((size_t)CTR_AUDIO_GRAIN * 2u * (size_t)CTR_WAVE_BUFS * sizeof(int16_t));
    if (!audio_buf_mem) {
      ndspExit();
      has_dsp = false;
    } else {
      for (int i = 0; i < CTR_WAVE_BUFS; i++) {
        wave_buf[i].data_vaddr = audio_buf_mem + (size_t)i * (size_t)CTR_AUDIO_GRAIN * 2u;
        wave_buf[i].nsamples = CTR_AUDIO_GRAIN;
        wave_buf[i].status = NDSP_WBUF_DONE;
      }
    }
  }

  dp_handheld_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.info = info;
  cfg.target = DP_HH_3DS;
  cfg.data_dir = data_dir;
  cfg.display_folder = disp_dir;
  cfg.audio_rate = CTR_AUDIO_RATE;
  cfg.has_extra_set = extra_set ? 1 : 0;
  cfg.extra_set_fn = extra_set;

  dp_handheld_state *hh = dp_handheld_create(&cfg);
  if (!hh) {
    if (has_dsp) {
      linearFree(audio_buf_mem);
      ndspExit();
    }
    gfxExit();
    return 1;
  }

  int wave_idx = 0;
  while (aptMainLoop()) {
    hidScanInput();
    u32 k_held = hidKeysHeld();
    circlePosition cpad;
    memset(&cpad, 0, sizeof cpad);
    hidCircleRead(&cpad);
    touchPosition touch;
    memset(&touch, 0, sizeof touch);
    if (k_held & KEY_TOUCH) hidTouchRead(&touch);

    dp_handheld_input hin;
    memset(&hin, 0, sizeof hin);
    hin.buttons = map_3ds_buttons(k_held, &cpad);
    const u32 chord = KEY_L | KEY_R | KEY_SELECT | KEY_START;
    hin.menu_chord = (k_held & chord) == chord;
    hin.ui_up = (k_held & KEY_DUP) != 0u;
    hin.ui_down = (k_held & KEY_DDOWN) != 0u;
    hin.ui_left = (k_held & KEY_DLEFT) != 0u;
    hin.ui_right = (k_held & KEY_DRIGHT) != 0u;
    hin.ui_accept = (k_held & KEY_A) != 0u;
    hin.ui_back = (k_held & KEY_B) != 0u;
    if (k_held & KEY_TOUCH) {
      hin.touch_down = 1;
      hin.touch_x = (int)touch.px;
      hin.touch_y = (int)touch.py;
    }

    if (!dp_handheld_step(hh, &hin)) break;

    int src_w = 0, src_h = 0;
    const uint32_t *src = dp_handheld_video_rgba(hh, &src_w, &src_h);
    u8 *top_fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    dp_handheld_blit_3ds_top_bgr8(src, src_w, src_h, top_fb, dp_handheld_get_integer_scale(hh));
    u8 *bot_fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    dp_handheld_render_3ds_bottom_bgr8(hh, bot_fb);

    if (has_dsp) {
      int submitted = 0;
      while (submitted < CTR_WAVE_BUFS &&
             wave_buf[wave_idx].status == NDSP_WBUF_DONE &&
             dp_handheld_audio_available(hh) >= CTR_AUDIO_GRAIN) {
        dp_handheld_sound_pcm16(hh, wave_buf[wave_idx].data_pcm16, CTR_AUDIO_GRAIN);
        DSP_FlushDataCache(wave_buf[wave_idx].data_vaddr, (u32)(CTR_AUDIO_GRAIN * 2u * sizeof(int16_t)));
        ndspChnWaveBufAdd(0, &wave_buf[wave_idx]);
        wave_idx = (wave_idx + 1) % CTR_WAVE_BUFS;
        submitted++;
      }
      float want_rate = ctr_drc_rate(dp_handheld_audio_available(hh));
#if !defined(DP_HANDHELD_MOCK)
      if (want_rate - last_dsp_rate > 1.0f || last_dsp_rate - want_rate > 1.0f) {
        ndspChnSetRate(0, want_rate);
        last_dsp_rate = want_rate;
      }
#else
      (void)want_rate;
      (void)last_dsp_rate;
#endif
    }

    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
  }

  dp_handheld_destroy(hh);
  if (has_dsp) {
    linearFree(audio_buf_mem);
    ndspExit();
  }
  gfxExit();
  return 0;
}

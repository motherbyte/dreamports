/*
 * PlayStation Vita host backend for single-game Dreamports GBA and NES builds.
 * Renders 960x544 RGBA8888 via sceDisplay double-buffering, reads controls +
 * left stick, and outputs 48 kHz stereo PCM audio through sceAudioOut.
 *
 * SPDX-License-Identifier: MIT
 */

#include "handhelds/handheld_core.h"

#include <psp2/audioout.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <string.h>

#define VITA_W 960
#define VITA_H 544
#define VITA_AUDIO_GRAIN 768

static uint32_t map_vita_buttons(const SceCtrlData *pad) {
  uint32_t b = 0u;
  if (pad->buttons & (SCE_CTRL_CROSS | SCE_CTRL_TRIANGLE)) b |= DP_HH_BTN_A;
  if (pad->buttons & (SCE_CTRL_CIRCLE | SCE_CTRL_SQUARE)) b |= DP_HH_BTN_B;
  if (pad->buttons & SCE_CTRL_SELECT) b |= DP_HH_BTN_SELECT;
  if (pad->buttons & SCE_CTRL_START) b |= DP_HH_BTN_START;
  if (pad->buttons & SCE_CTRL_RIGHT) b |= DP_HH_BTN_RIGHT;
  if (pad->buttons & SCE_CTRL_LEFT) b |= DP_HH_BTN_LEFT;
  if (pad->buttons & SCE_CTRL_UP) b |= DP_HH_BTN_UP;
  if (pad->buttons & SCE_CTRL_DOWN) b |= DP_HH_BTN_DOWN;
  if (pad->buttons & SCE_CTRL_RTRIGGER) b |= DP_HH_BTN_R;
  if (pad->buttons & SCE_CTRL_LTRIGGER) b |= DP_HH_BTN_L;
  if (pad->lx > 168u) b |= DP_HH_BTN_RIGHT;
  if (pad->lx < 88u) b |= DP_HH_BTN_LEFT;
  if (pad->ly < 88u) b |= DP_HH_BTN_UP;
  if (pad->ly > 168u) b |= DP_HH_BTN_DOWN;
  return b;
}

int dp_handheld_main_vita(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t)) {
  if (!info) return 1;

  const char *gid = (info->game_id && info->game_id[0]) ? info->game_id : "game";
  char data_dir[256];
  char disp_dir[256];
  snprintf(disp_dir, sizeof disp_dir, "ux0:data/dreamports/%.64s", gid);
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

  size_t fb_bytes = (size_t)VITA_W * (size_t)VITA_H * sizeof(uint32_t);
  size_t total_alloc = (fb_bytes * 2u + 0x3FFFFu) & ~(size_t)0x3FFFFu;
  SceUID fb_uid = sceKernelAllocMemBlock("dp_vita_fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, (int)total_alloc, NULL);
  if (fb_uid < 0) return 1;

  void *fb_base = NULL;
  if (sceKernelGetMemBlockBase(fb_uid, &fb_base) < 0 || !fb_base) {
    sceKernelFreeMemBlock(fb_uid);
    return 1;
  }
  memset(fb_base, 0, total_alloc);
  uint32_t *fbs[2] = {
    (uint32_t *)fb_base,
    (uint32_t *)((uint8_t *)fb_base + fb_bytes)
  };

  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  int audio_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, VITA_AUDIO_GRAIN, 48000, SCE_AUDIO_OUT_MODE_STEREO);

  dp_handheld_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.info = info;
  cfg.target = DP_HH_VITA;
  cfg.data_dir = data_dir;
  cfg.display_folder = disp_dir;
  cfg.audio_rate = 48000;
  cfg.has_extra_set = extra_set ? 1 : 0;
  cfg.extra_set_fn = extra_set;

  dp_handheld_state *hh = dp_handheld_create(&cfg);
  if (!hh) {
    if (audio_port >= 0) sceAudioOutReleasePort(audio_port);
    sceKernelFreeMemBlock(fb_uid);
    return 1;
  }

  int16_t pcm[VITA_AUDIO_GRAIN * 2];
  int fb_idx = 0;
  int fb_cleared[2] = { 0, 0 }, fb_sw[2] = { -1, -1 }, fb_sh[2] = { -1, -1 }, fb_si[2] = { -1, -1 };

  for (;;) {
#if defined(DP_HANDHELD_MOCK)
    if (mock->max_frames > 0 && mock->frames_rendered >= mock->max_frames) break;
#endif
    SceCtrlData pad;
    memset(&pad, 0, sizeof pad);
    sceCtrlPeekBufferPositive(0, &pad, 1);

    dp_handheld_input hin;
    memset(&hin, 0, sizeof hin);
    hin.buttons = map_vita_buttons(&pad);
    const uint32_t chord = SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_SELECT | SCE_CTRL_START;
    hin.menu_chord = (pad.buttons & chord) == chord;
    hin.ui_up = (pad.buttons & SCE_CTRL_UP) != 0u;
    hin.ui_down = (pad.buttons & SCE_CTRL_DOWN) != 0u;
    hin.ui_left = (pad.buttons & SCE_CTRL_LEFT) != 0u;
    hin.ui_right = (pad.buttons & SCE_CTRL_RIGHT) != 0u;
    hin.ui_accept = (pad.buttons & SCE_CTRL_CROSS) != 0u;
    hin.ui_back = (pad.buttons & SCE_CTRL_CIRCLE) != 0u;

    if (!dp_handheld_step(hh, &hin)) break;

    int src_w = 0, src_h = 0;
    const uint32_t *src = dp_handheld_video_rgba(hh, &src_w, &src_h);
    int iscale = dp_handheld_get_integer_scale(hh);
    int clear = !fb_cleared[fb_idx] || fb_sw[fb_idx] != src_w || fb_sh[fb_idx] != src_h || fb_si[fb_idx] != iscale;
    dp_handheld_blit_rgba8888_ex(
      src, src_w, src_h,
      fbs[fb_idx], VITA_W, VITA_H, VITA_W,
      iscale, clear
    );
    fb_cleared[fb_idx] = 1; fb_sw[fb_idx] = src_w; fb_sh[fb_idx] = src_h; fb_si[fb_idx] = iscale;

    SceDisplayFrameBuf dfb;
    memset(&dfb, 0, sizeof dfb);
    dfb.size = (uint32_t)sizeof(dfb);
    dfb.base = fbs[fb_idx];
    dfb.pitch = VITA_W;
    dfb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    dfb.width = VITA_W;
    dfb.height = VITA_H;
    sceDisplaySetFrameBuf(&dfb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    fb_idx ^= 1;

    if (audio_port >= 0) {
      int drained = 0;
      while (dp_handheld_audio_available(hh) >= VITA_AUDIO_GRAIN) {
        dp_handheld_sound_pcm16(hh, pcm, VITA_AUDIO_GRAIN);
        sceAudioOutOutput(audio_port, pcm);
        drained = 1;
      }
#if !defined(DP_HANDHELD_MOCK)
      if (!drained) sceDisplayWaitVblankStart();
#else
      (void)drained;
#endif
    } else {
      sceDisplayWaitVblankStart();
    }
  }

  dp_handheld_destroy(hh);
  if (audio_port >= 0) sceAudioOutReleasePort(audio_port);
  sceKernelFreeMemBlock(fb_uid);
  sceKernelExitProcess(0);
  return 0;
}

/*
 * PlayStation Portable host backend for single-game Dreamports GBA builds.
 * Renders 480x272 (512-pixel stride) double-buffered 8888 frames with D-cache
 * writeback, reads analog/digital controls + Home exit callback, and plays
 * 44.1 kHz stereo PCM audio via sceAudio.
 *
 * SPDX-License-Identifier: MIT
 */

#include "handhelds/handheld_core.h"

#include <pspaudio.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__psp__) || defined(PSP)
PSP_MODULE_INFO("dreamports_gba", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);
#endif

#define PSP_W 480
#define PSP_H 272
#define PSP_STRIDE 512
/* 704 = 11 * 64 (valid PSP 64-sample grain), below 735 samples/frame at 44.1 kHz / 60 Hz so every frame feeds audio without 25-frame vblank hitches. */
#define PSP_AUDIO_GRAIN 704

static volatile int g_psp_running = 1;

static int psp_exit_cb(int arg1, int arg2, void *common) {
  (void)arg1;
  (void)arg2;
  (void)common;
  g_psp_running = 0;
  return 0;
}

static int psp_cb_thread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  int cbid = sceKernelCreateCallback("dp_exit_cb", psp_exit_cb, NULL);
  if (cbid >= 0) sceKernelRegisterExitCallback(cbid);
  sceKernelSleepThreadCB();
  return 0;
}

static uint32_t map_psp_gba_buttons(const SceCtrlData *pad) {
  uint32_t g = 0u;
  if (pad->Buttons & (PSP_CTRL_CROSS | PSP_CTRL_TRIANGLE)) g |= 0x001u;
  if (pad->Buttons & (PSP_CTRL_CIRCLE | PSP_CTRL_SQUARE)) g |= 0x002u;
  if (pad->Buttons & PSP_CTRL_SELECT) g |= 0x004u;
  if (pad->Buttons & PSP_CTRL_START) g |= 0x008u;
  if (pad->Buttons & PSP_CTRL_RIGHT) g |= 0x010u;
  if (pad->Buttons & PSP_CTRL_LEFT) g |= 0x020u;
  if (pad->Buttons & PSP_CTRL_UP) g |= 0x040u;
  if (pad->Buttons & PSP_CTRL_DOWN) g |= 0x080u;
  if (pad->Buttons & PSP_CTRL_RTRIGGER) g |= 0x100u;
  if (pad->Buttons & PSP_CTRL_LTRIGGER) g |= 0x200u;
  if (pad->Lx > 168u) g |= 0x010u;
  if (pad->Lx < 88u) g |= 0x020u;
  if (pad->Ly < 88u) g |= 0x040u;
  if (pad->Ly > 168u) g |= 0x080u;
  return g;
}

int dp_handheld_main_psp(const dp_module_info *info, void (*extra_set)(uint32_t, int32_t)) {
  if (!info) return 1;
  g_psp_running = 1;

  int thid = sceKernelCreateThread("dp_cb_thread", psp_cb_thread, 0x11, 0xFA0, 0, NULL);
  if (thid >= 0) sceKernelStartThread(thid, 0, NULL);

  const char *gid = (info->game_id && info->game_id[0]) ? info->game_id : "game";
  char data_dir[256];
  char fallback_dir[256];
  char disp_dir[256];
  snprintf(disp_dir, sizeof disp_dir, "ms0:/PSP/GAME/%.64s", gid);
  snprintf(fallback_dir, sizeof fallback_dir, "ms0:/dreamports/%.64s", gid);
#if defined(DP_HANDHELD_MOCK)
  dp_mock_hh_state *mock = dp_mock_hh_get();
  if (mock->data_dir_override && mock->data_dir_override[0]) {
    snprintf(data_dir, sizeof data_dir, "%s", mock->data_dir_override);
  } else {
    snprintf(data_dir, sizeof data_dir, "%s", disp_dir);
  }
  if (mock->fallback_dir_override && mock->fallback_dir_override[0]) {
    snprintf(fallback_dir, sizeof fallback_dir, "%s", mock->fallback_dir_override);
  }
#else
  snprintf(data_dir, sizeof data_dir, "%s", disp_dir);
#endif

  size_t plane_words = (size_t)PSP_STRIDE * (size_t)PSP_H;
  void *raw_fb = calloc(1u, plane_words * 2u * sizeof(uint32_t) + 64u);
  if (!raw_fb) return 1;
  uintptr_t aligned = ((uintptr_t)raw_fb + 63u) & ~(uintptr_t)63u;
  uint32_t *fbs[2] = { (uint32_t *)aligned, (uint32_t *)aligned + plane_words };

  sceDisplaySetMode(0, PSP_W, PSP_H);
  sceCtrlSetSamplingCycle(0);
  sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
  int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, PSP_AUDIO_GRAIN, PSP_AUDIO_FORMAT_STEREO);

  dp_handheld_config cfg;
  memset(&cfg, 0, sizeof cfg);
  cfg.info = info;
  cfg.target = DP_HH_PSP;
  cfg.data_dir = data_dir;
  cfg.fallback_dir = fallback_dir;
  cfg.display_folder = disp_dir;
  cfg.audio_rate = 44100;
  cfg.has_extra_set = extra_set ? 1 : 0;
  cfg.extra_set_fn = extra_set;

  dp_handheld_state *hh = dp_handheld_create(&cfg);
  if (!hh) {
    if (ch >= 0) sceAudioChRelease(ch);
    free(raw_fb);
    return 1;
  }

  int16_t pcm[PSP_AUDIO_GRAIN * 2];
  int fb_idx = 0;

  while (g_psp_running) {
#if defined(DP_HANDHELD_MOCK)
    if (mock->max_frames > 0 && mock->frames_rendered >= mock->max_frames) break;
#endif
    SceCtrlData pad;
    memset(&pad, 0, sizeof pad);
    sceCtrlPeekBufferPositive(&pad, 1);

    dp_handheld_input hin;
    memset(&hin, 0, sizeof hin);
    hin.gba_buttons = map_psp_gba_buttons(&pad);
    const uint32_t chord = PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT | PSP_CTRL_START;
    hin.menu_chord = (pad.Buttons & chord) == chord;
    hin.ui_up = (pad.Buttons & PSP_CTRL_UP) != 0u;
    hin.ui_down = (pad.Buttons & PSP_CTRL_DOWN) != 0u;
    hin.ui_left = (pad.Buttons & PSP_CTRL_LEFT) != 0u;
    hin.ui_right = (pad.Buttons & PSP_CTRL_RIGHT) != 0u;
    hin.ui_accept = (pad.Buttons & PSP_CTRL_CROSS) != 0u;
    hin.ui_back = (pad.Buttons & PSP_CTRL_CIRCLE) != 0u;

    if (!dp_handheld_step(hh, &hin)) break;

    int src_w = 0, src_h = 0;
    const uint32_t *src = dp_handheld_video_rgba(hh, &src_w, &src_h);
    dp_handheld_blit_rgba8888(
      src, src_w, src_h,
      fbs[fb_idx], PSP_W, PSP_H, PSP_STRIDE,
      dp_handheld_get_integer_scale(hh)
    );
    sceKernelDcacheWritebackRange(fbs[fb_idx], (unsigned int)(plane_words * sizeof(uint32_t)));
    sceDisplaySetFrameBuf(fbs[fb_idx], PSP_STRIDE, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    fb_idx ^= 1;

    if (ch >= 0) {
      int drained = 0;
      while (dp_handheld_audio_available(hh) >= PSP_AUDIO_GRAIN) {
        dp_handheld_sound_pcm16(hh, pcm, PSP_AUDIO_GRAIN);
        sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, pcm);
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
  if (ch >= 0) sceAudioChRelease(ch);
  free(raw_fb);
  sceKernelExitGame();
  return 0;
}

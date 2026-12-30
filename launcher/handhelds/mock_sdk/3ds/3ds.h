/* SPDX-License-Identifier: MIT */
#ifndef DP_MOCK_3DS_H
#define DP_MOCK_3DS_H
#include "dp_mock_handheld.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int16_t s16;

typedef enum { GFX_TOP = 0, GFX_BOTTOM = 1 } gfxScreen_t;
typedef enum { GFX_LEFT = 0, GFX_RIGHT = 1 } gfx3dSide_t;
typedef enum { NDSP_OUTPUT_STEREO = 1 } ndspOutputMode;
typedef enum { NDSP_INTERP_LINEAR = 1 } ndspInterpType;
#define NDSP_FORMAT_STEREO_PCM16 1
#define NDSP_WBUF_DONE 4

#define KEY_A      (1u << 0)
#define KEY_B      (1u << 1)
#define KEY_SELECT (1u << 2)
#define KEY_START  (1u << 3)
#define KEY_DRIGHT (1u << 4)
#define KEY_DLEFT  (1u << 5)
#define KEY_DUP    (1u << 6)
#define KEY_DDOWN  (1u << 7)
#define KEY_R      (1u << 8)
#define KEY_L      (1u << 9)
#define KEY_X      (1u << 10)
#define KEY_Y      (1u << 11)
#define KEY_TOUCH  (1u << 20)

typedef struct { u16 px; u16 py; } touchPosition;
typedef struct { s16 dx; s16 dy; } circlePosition;
typedef struct {
  union { void *data_vaddr; s16 *data_pcm16; };
  u32 nsamples;
  u8 status;
  bool looping;
} ndspWaveBuf;

static inline void gfxInitDefault(void) {}
static inline void gfxSetDoubleBuffering(gfxScreen_t screen, bool dbl) { (void)screen; (void)dbl; }
static inline u8 *gfxGetFramebuffer(gfxScreen_t screen, gfx3dSide_t side, u16 *width, u16 *height) {
  (void)side;
  dp_mock_hh_state *m = dp_mock_hh_get();
  if (screen == GFX_TOP) {
    if (width) *width = 240;
    if (height) *height = 400;
    m->top_updated++;
    return m->top_bgr8;
  }
  if (width) *width = 240;
  if (height) *height = 320;
  m->bot_updated++;
  return m->bot_bgr8;
}
static inline void gfxFlushBuffers(void) {}
static inline void gfxSwapBuffers(void) { dp_mock_hh_get()->frames_rendered++; }
static inline void gspWaitForVBlank(void) {}
static inline void gfxExit(void) {}
static inline bool aptMainLoop(void) {
  dp_mock_hh_state *m = dp_mock_hh_get();
  return m->max_frames <= 0 || m->frames_rendered < m->max_frames;
}
static inline void hidScanInput(void) {}
static inline u32 hidKeysHeld(void) {
  dp_mock_hh_state *m = dp_mock_hh_get();
  int idx = m->frames_rendered < m->seq_len ? m->frames_rendered : (m->seq_len > 0 ? m->seq_len - 1 : 0);
  u32 k = m->seq_len > 0 ? m->held_buttons_sequence[idx] : 0u;
  if (m->seq_len > 0 && m->touch_down_sequence[idx]) k |= KEY_TOUCH;
  return k;
}
static inline void hidTouchRead(touchPosition *pos) {
  dp_mock_hh_state *m = dp_mock_hh_get();
  int idx = m->frames_rendered < m->seq_len ? m->frames_rendered : (m->seq_len > 0 ? m->seq_len - 1 : 0);
  pos->px = (u16)(m->seq_len > 0 ? m->touch_x_sequence[idx] : 0);
  pos->py = (u16)(m->seq_len > 0 ? m->touch_y_sequence[idx] : 0);
}
static inline void hidCircleRead(circlePosition *pos) {
  dp_mock_hh_state *m = dp_mock_hh_get();
  int idx = m->frames_rendered < m->seq_len ? m->frames_rendered : (m->seq_len > 0 ? m->seq_len - 1 : 0);
  pos->dx = m->seq_len > 0 ? m->circle_dx_sequence[idx] : 0;
  pos->dy = m->seq_len > 0 ? m->circle_dy_sequence[idx] : 0;
}
static inline int ndspInit(void) { dp_mock_hh_get()->audio_rate = 32768; return 0; }
static inline void ndspExit(void) {}
static inline void ndspSetOutputMode(ndspOutputMode mode) { (void)mode; }
static inline void ndspChnSetInterp(int id, ndspInterpType type) { (void)id; (void)type; }
static inline void ndspChnSetRate(int id, float rate) { (void)id; dp_mock_hh_get()->audio_rate = (int)rate; }
static inline void ndspChnSetFormat(int id, u16 format) { (void)id; (void)format; }
static inline void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf) {
  (void)id;
  if (buf && buf->data_pcm16 && buf->nsamples > 0u) {
    dp_mock_hh_push_audio(buf->data_pcm16, (int)buf->nsamples);
    buf->status = NDSP_WBUF_DONE;
  }
}
static inline void *linearAlloc(size_t size) { return calloc(1u, size ? size : 1u); }
static inline void linearFree(void *mem) { free(mem); }
static inline void DSP_FlushDataCache(const void *addr, u32 size) { (void)addr; (void)size; }
#endif

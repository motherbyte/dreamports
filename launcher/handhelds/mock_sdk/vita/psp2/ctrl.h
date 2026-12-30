/* SPDX-License-Identifier: MIT */
#ifndef DP_MOCK_VITA_CTRL_H
#define DP_MOCK_VITA_CTRL_H
#include "dp_mock_handheld.h"
#define SCE_CTRL_MODE_ANALOG 1
#define SCE_CTRL_SELECT   0x00000001u
#define SCE_CTRL_START    0x00000008u
#define SCE_CTRL_UP       0x00000010u
#define SCE_CTRL_RIGHT    0x00000020u
#define SCE_CTRL_DOWN     0x00000040u
#define SCE_CTRL_LEFT     0x00000080u
#define SCE_CTRL_LTRIGGER 0x00000100u
#define SCE_CTRL_RTRIGGER 0x00000200u
#define SCE_CTRL_TRIANGLE 0x00001000u
#define SCE_CTRL_CIRCLE   0x00002000u
#define SCE_CTRL_CROSS    0x00004000u
#define SCE_CTRL_SQUARE   0x00008000u
typedef struct SceCtrlData {
  uint64_t timeStamp;
  uint32_t buttons;
  uint8_t lx, ly, rx, ry;
} SceCtrlData;
static inline int sceCtrlSetSamplingMode(int mode) { (void)mode; return 0; }
static inline int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int count) {
  (void)port; (void)count;
  dp_mock_hh_state *m = dp_mock_hh_get();
  int idx = m->frames_rendered < m->seq_len ? m->frames_rendered : (m->seq_len > 0 ? m->seq_len - 1 : 0);
  pad->buttons = m->seq_len > 0 ? m->held_buttons_sequence[idx] : 0u;
  pad->lx = (m->seq_len > 0 && m->lx_sequence[idx]) ? m->lx_sequence[idx] : 128u;
  pad->ly = (m->seq_len > 0 && m->ly_sequence[idx]) ? m->ly_sequence[idx] : 128u;
  pad->rx = 128u; pad->ry = 128u;
  return 1;
}
#endif

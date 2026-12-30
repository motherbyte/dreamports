/* SPDX-License-Identifier: MIT */
#ifndef DP_MOCK_PSP_CTRL_H
#define DP_MOCK_PSP_CTRL_H
#include "dp_mock_handheld.h"
#define PSP_CTRL_MODE_ANALOG 1
#define PSP_CTRL_SELECT   0x000001u
#define PSP_CTRL_START    0x000008u
#define PSP_CTRL_UP       0x000010u
#define PSP_CTRL_RIGHT    0x000020u
#define PSP_CTRL_DOWN     0x000040u
#define PSP_CTRL_LEFT     0x000080u
#define PSP_CTRL_LTRIGGER 0x000100u
#define PSP_CTRL_RTRIGGER 0x000200u
#define PSP_CTRL_TRIANGLE 0x001000u
#define PSP_CTRL_CIRCLE   0x002000u
#define PSP_CTRL_CROSS    0x004000u
#define PSP_CTRL_SQUARE   0x008000u
typedef struct SceCtrlData {
  uint32_t TimeStamp;
  uint32_t Buttons;
  uint8_t Lx;
  uint8_t Ly;
  uint8_t Rsrv[6];
} SceCtrlData;
static inline int sceCtrlSetSamplingCycle(int cycle) { (void)cycle; return 0; }
static inline int sceCtrlSetSamplingMode(int mode) { (void)mode; return 0; }
static inline int sceCtrlPeekBufferPositive(SceCtrlData *pad, int count) {
  (void)count;
  dp_mock_hh_state *m = dp_mock_hh_get();
  int idx = m->frames_rendered < m->seq_len ? m->frames_rendered : (m->seq_len > 0 ? m->seq_len - 1 : 0);
  pad->Buttons = m->seq_len > 0 ? m->held_buttons_sequence[idx] : 0u;
  pad->Lx = (m->seq_len > 0 && m->lx_sequence[idx]) ? m->lx_sequence[idx] : 128u;
  pad->Ly = (m->seq_len > 0 && m->ly_sequence[idx]) ? m->ly_sequence[idx] : 128u;
  return 1;
}
#endif

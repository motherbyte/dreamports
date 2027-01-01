// A screen's fade: how dark or light the whole picture is, and how fast it changes.
#ifndef SCREEN_FADE_H
#define SCREEN_FADE_H
#include "console.h"

// which of the display's two windows the fade covers the screen with
#define SCREEN_FADE_USE_WINDOW_0 0
#define SCREEN_FADE_USE_WINDOW_1 1
// from dark to the picture, or from the picture to dark
#define SCREEN_FADE_FLAG_DARKEN 0
#define SCREEN_FADE_FLAG_LIGHTEN 1
#define SCREEN_FADE_FLAG_2 2
#define SCREEN_FADE_RUNNING 0
#define SCREEN_FADE_COMPLETE 1
// how far a fade goes: twice the display's own 16 steps
#define SCREEN_FADE_BLEND_MAX 32

struct ScreenFade {
  /* 0x00 */ s16 window;
  /* 0x02 */ s16 flags;
  /* 0x04 */ s16 brightness;   // in 256ths, as its speed is
  /* 0x06 */ s16 speed;
  /* 0x08 */ s16 bldCnt;
  /* 0x0A */ s16 bldAlpha;
};

u8 UpdateScreenFade(struct ScreenFade *fade);

#endif

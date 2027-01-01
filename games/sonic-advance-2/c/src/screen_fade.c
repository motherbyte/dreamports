// The fades between screens.
#include "core.h"
#include "screen_fade.h"
#include "time.h"

enum { WIN0H, WIN1H, WIN0V, WIN1V, WININ, WINOUT };
#define DISPCNT_WIN0_ON 0x2000
#define DISPCNT_WIN1_ON 0x4000
#define WHOLE_WIDTH 240
#define WHOLE_HEIGHT 160

// one of the two windows over the whole screen, everything in it blended, and how far the blend is now
static inline void fade_to_registers(struct ScreenFade *fade) {
#ifndef MATCHING
  u32 at = (u32)fade;
#endif
  TIME(0x0802D4CC, 0x0802D4D6, fade->window != SCREEN_FADE_USE_WINDOW_0 ? 0x0802D4D9 : 0x0802D505, at);
  if (fade->window != SCREEN_FADE_USE_WINDOW_0) {
    gDispCnt |= DISPCNT_WIN1_ON;
    gWinRegs[WIN1H] = WHOLE_WIDTH;
    gWinRegs[WIN1V] = WHOLE_HEIGHT;
    gWinRegs[WININ] |= 0x3F00;
    gWinRegs[WINOUT] |= 0x1F;
    TIME(0x0802D4D8, 0x0802D4F8, 0x0802D521, IW, IW, IW, IW, IW);
  } else {
    gDispCnt |= DISPCNT_WIN0_ON;
    gWinRegs[WIN0H] = WHOLE_WIDTH;
    gWinRegs[WIN0V] = WHOLE_HEIGHT;
    gWinRegs[WININ] |= 0x3F;
    gWinRegs[WINOUT] |= 0x1F;
    TIME(0x0802D504, 0x0802D51E, 0x0802D521, IW, IW, IW, IW, IW);
  }

  gBldRegs.bldCnt = fade->bldCnt;
  gBldRegs.bldAlpha = fade->bldAlpha;

  TIME(0x0802D520, 0x0802D540, (fade->flags & SCREEN_FADE_FLAG_LIGHTEN) ? 0x0802D543 : 0x0802D559, IW, IW, IW, at, IW, at, IW, at);
  if (fade->flags & SCREEN_FADE_FLAG_LIGHTEN) {
    gBldRegs.bldY = fade->brightness >> 8;
    TIME(0x0802D542, 0x0802D548, 0x0802D563, at);
  } else {
    gBldRegs.bldY = SCREEN_FADE_BLEND_MAX - (fade->brightness >> 8);
    TIME(0x0802D558, 0x0802D560, 0x0802D563, at);
  }
  TIME(0x0802D562, 0x0802D56C, gBldRegs.bldY >= SCREEN_FADE_BLEND_MAX ? 0x0802D56F : 0x0802D573, IW, at, IW);
  if (gBldRegs.bldY >= SCREEN_FADE_BLEND_MAX) {
    gBldRegs.bldY = SCREEN_FADE_BLEND_MAX;
    TIME(0x0802D56E, 0x0802D570, 0x0802D573, IW);
  }
  gBldRegs.bldY /= 2;
}

/** UpdateScreenFade, 0x0802D4CC: a frame of a fade: the picture as far into it as it is, and the fade on by its speed.
 *  Gives back 1 once it's over. */
u8 UpdateScreenFade(struct ScreenFade *fade) {
  fade_to_registers(fade);

  fade->brightness += fade->speed;
  TIME(0x0802D572, 0x0802D584, fade->brightness >= SCREEN_FADE_BLEND_MAX << 8 ? 0x0802D591 : 0x0802D587, IW, IW, (u32)fade, (u32)fade);
  if (fade->brightness >= SCREEN_FADE_BLEND_MAX << 8) {
    fade->brightness = SCREEN_FADE_BLEND_MAX << 8;
    TIME(0x0802D590, 0x0802D596, 0x0802D599, (u32)fade);
    TIME(0x0802D598, 0x0802D59C, BACK);
    return SCREEN_FADE_COMPLETE;
  }
  TIME(0x0802D586, 0x0802D588, 0x0802D599);
  TIME(0x0802D598, 0x0802D59C, BACK);
  return SCREEN_FADE_RUNNING;
}

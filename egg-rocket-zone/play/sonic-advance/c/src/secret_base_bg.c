// Secret Base's background: its sky outside, and its walls inside, each line moved by the H-blank's copy.
#include "stage_init.h"
#include "time.h"

s32 Div(s32 num, s32 denom);

// (for the console's time: a division by the compiler's library, __divsi3 at 0x08099880, and one by the BIOS's stub at
// 0x080997E4, its swi and its way back)
#ifdef MATCHING
#define BG_DIVSI3_TIME(num, denom)
#define BG_DIV_TIME(num, denom)
#else
#define BG_DIVSI3_TIME(num, denom) gba_clock_divsi3(0x08099880, (s32)(num), (s32)(denom), BACK)
#define BG_DIV_TIME(num, denom)                                                                                   \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif

/** StageBgUpdate_Zone2_Interior, 0x0803E844: Secret Base's background inside its walls, background 3 a quarter as
 *  fast as the camera, and each of its lines moved by the H-blank's copy: its wall in four bands of 64 lines, each
 *  shown from where the band before ends, then three thin bars of 16 lines at half the camera's speed, 32 and 64
 *  pixels apart, and one bar of 24 lines at two thirds of it in front. */
void StageBgUpdate_Zone2_Interior(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  s32 scrollX, scrollY;
  u32 *offsets;
  s32 line, value, band, wallY;
  s32 i, top;

  gBgScrollRegs[3][0] = cam->unk28 = scrollX = (x >> 2) % 256u;
  gBgScrollRegs[3][1] = cam->unk2A = scrollY = (y >> 2) % 256u;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)0x0400001C;
  gHBlankCopySize = 4;

  offsets = gBgOffsetsHBlankPrimary;
  wallY = scrollY % 64u;

  // the wall's first band, from the line it starts above the screen
  band = 0;
  value = ((wallY - band) << 16) | scrollX;
  // (for the console's time: each band always has lines, and each line, as the original goes through them, its test,
  // its store where it has one, and the test whether the band has more)
  TIME(0x0803E844, 0x0803E896, 0x0803E899, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x0803E898, 0x0803E898, 0x0803E89B);
  for (line = -wallY; line < -wallY + 64; line++) {
    TIME(0x0803E89A, 0x0803E89C, line < 0 ? 0x0803E8A1 : 0x0803E89F);
    if (line >= 0) *offsets++ = value;
    TIME(line < 0 ? 0x0803E8A0 : 0x0803E89E, 0x0803E8A4, line + 1 < -wallY + 64 ? 0x0803E89B : 0x0803E8A7, (u32)(offsets - 1));
  }

  // its second, whole on the screen
  band += 64;
  value = ((wallY - band) << 16) | scrollX;
  TIME(0x0803E8A6, 0x0803E8D2, 0x0803E8D5);
  TIME(0x0803E8D4, 0x0803E8D6, 0x0803E8D9);
  for (; line < -wallY + (band + 64); line++) {
    *offsets++ = value;
    TIME(0x0803E8D8, 0x0803E8DE, line + 1 < -wallY + (band + 64) ? 0x0803E8D9 : 0x0803E8E1, (u32)(offsets - 1));
  }

  // its third and fourth, down to the screen's last line
  band += 64;
  value = ((wallY - band) << 16) | scrollX;
  TIME(0x0803E8E0, 0x0803E8F2, 0x0803E8F5);
  for (; line < -wallY + (band + 64); line++) {
    TIME(0x0803E8F4, 0x0803E8F6, line >= DISPLAY_HEIGHT ? 0x0803E8FB : 0x0803E8F9);
    if (line < DISPLAY_HEIGHT) *offsets++ = value;
    TIME(line >= DISPLAY_HEIGHT ? 0x0803E8FA : 0x0803E8F8, 0x0803E8FE, line + 1 < -wallY + (band + 64) ? 0x0803E8F5 : 0x0803E901,
         (u32)(offsets - 1));
  }

  band += 64;
  value = ((wallY - band) << 16) | scrollX;
  TIME(0x0803E900, 0x0803E910, 0x0803E913);
  for (; line < -wallY + (band + 64); line++) {
    TIME(0x0803E912, 0x0803E914, line >= DISPLAY_HEIGHT ? 0x0803E919 : 0x0803E917);
    if (line < DISPLAY_HEIGHT) *offsets++ = value;
    TIME(line >= DISPLAY_HEIGHT ? 0x0803E918 : 0x0803E916, 0x0803E91C, line + 1 < -wallY + (band + 64) ? 0x0803E913 : 0x0803E91F,
         (u32)(offsets - 1));
  }

  // the three thin bars, each where its own lines are
  TIME(0x0803E91E, 0x0803E92C, 0x0803E92F, IW);
  for (i = 0; i < 3; i++) {
    scrollX = ((x >> 1) + (i << 5)) & 0xFF;
    scrollY = ((y >> 1) + (i << 6)) & 0xFF;
    scrollY = -scrollY & 0xFF;
    offsets = gBgOffsetsHBlankPrimary;
    // (for the console's time: each bar always has lines, and each line its tests, its store where it's on the
    // screen, and the test whether the bar has more)
    TIME(0x0803E92E, 0x0803E94A, 0x0803E94D);
    TIME(0x0803E94C, 0x0803E954, 0x0803E957);
    for (line = scrollY - 16; line < scrollY; line++) {
#ifndef MATCHING
      int shown = line >= 0 && line < DISPLAY_HEIGHT;
      TIME(0x0803E956, line < 0 ? 0x0803E958 : 0x0803E95C, shown ? 0x0803E95F : 0x0803E965);
#endif
      if (line >= 0 && line < DISPLAY_HEIGHT) {
        value = ((80 - scrollY) << 16) | scrollX;
        offsets[line] = value;
      }
      TIME(shown ? 0x0803E95E : 0x0803E964, 0x0803E96A, line + 1 < scrollY ? 0x0803E957 : 0x0803E96D, (u32)offsets + 4 * line);
    }
    TIME(0x0803E96C, 0x0803E970, i < 2 ? 0x0803E92F : 0x0803E973);
  }

  // and the big bar in front
  TIME(0x0803E972, 0x0803E978, 0x08099881);
  BG_DIVSI3_TIME(x << 1, 3);
  scrollX = (((x << 1) / 3) + (i << 5)) & 0xFF;
  TIME(0x0803E97A, 0x0803E988, 0x08099881);
  BG_DIVSI3_TIME(y << 1, 3);
  scrollY = (((y << 1) / 3) + (i << 6) + (i << 5)) & 0xFF;
  top = -scrollY & 0xFF;
  offsets = gBgOffsetsHBlankPrimary;
  TIME(0x0803E98A, 0x0803E9A0, 0x0803E9A3, IW);
  TIME(0x0803E9A2, 0x0803E9AA, 0x0803E9AD);
  for (line = top - 24; line < top; line++) {
#ifndef MATCHING
    int shown = line >= 0 && line < DISPLAY_HEIGHT;
    TIME(0x0803E9AC, line < 0 ? 0x0803E9AE : 0x0803E9B2, shown ? 0x0803E9B5 : 0x0803E9BB);
#endif
    if (line >= 0 && line < DISPLAY_HEIGHT) {
      value = ((104 - top) << 16) | scrollX;
      offsets[line] = value;
    }
    TIME(shown ? 0x0803E9B4 : 0x0803E9BA, 0x0803E9C0, line + 1 < top ? 0x0803E9AD : 0x0803E9C3, (u32)offsets + 4 * line);
  }
  TIME(0x0803E9C2, 0x0803E9D0, BACK);
}

/** StageBgUpdate_Zone2Act1, 0x0803F820: Secret Base act 1's background: outside, up to x 1487 of the stage, its sky
 *  moved by a 78th of the camera across and held at its bottom, and the walls inside past that. */
void StageBgUpdate_Zone2Act1(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;

  x -= cam->unk10;
  y -= cam->unk12;
  TIME(0x0803F820, 0x0803F836, x < 1488 ? 0x0803F839 : 0x0803F861, IW, IW);

  if (x < 1488) {
    TIME(0x0803F838, 0x0803F840, 0x080997E5);
    BG_DIV_TIME(x * 16, 78 * 16);
    gBgScrollRegs[3][0] = cam->unk28 = Div(x * 16, 78 * 16);
    gBgScrollRegs[3][1] = cam->unk2A = 512 - DISPLAY_HEIGHT;
    TIME(0x0803F842, 0x0803F850, 0x0803F867, IW, IW, IW, IW);
  } else {
    TIME(0x0803F860, 0x0803F864, 0x0803E845);
    StageBgUpdate_Zone2_Interior(x, y);
  }
  TIME(0x0803F866, 0x0803F86A, BACK);
}

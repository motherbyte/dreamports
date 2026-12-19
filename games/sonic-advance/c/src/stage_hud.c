// The stage's HUD: its task and its pictures, in C.
#include "stage_init.h"
#include "time.h"
#include "ui.h"
#include "ui_draw.h"
#include "extra_hooks.h"

#ifdef MATCHING
#define HUD_DIV_TIME(num, denom)
#else
#define HUD_DIV_TIME(num, denom)                                                                                  \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif

struct StageUiGraphic {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ u32 unkC;
  /* 0x10 */ u32 unk10;
  /* 0x14 */ u32 unk14;
  /* 0x18 */ u32 unk18;
};

extern struct StageUiGraphic gUiGraphics[];

/** The HUD's time, as its task draws it: minutes, a colon, two of seconds, a colon and two of hundredths. */
struct StageHudDigits {
  /* 0x00 */ u8 unk0;
  /* 0x01 */ u8 unk1;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u8 unk4;
  /* 0x05 */ u8 unk5;
  /* 0x06 */ u8 unk6;
  /* 0x07 */ u8 filler7[1];
};

/** The HUD's task's own memory: each counter's digits as UI characters, a digit being its value and 0x20. */
struct StageHud {
  /* 0x00 */ u8 rings[3];
  /* 0x03 */ u8 filler3[0x0D];
  /* 0x10 */ u8 score[10];
  /* 0x1A */ u8 filler1A[6];
  /* 0x20 */ struct StageHudDigits digits;
  /* 0x28 */ u8 filler28[8];
  /* 0x30 */ u8 lives;
  /* 0x31 */ u8 filler31[0x0F];
  /* 0x40 */ u16 unk40;
  /* 0x42 */ u8 filler42[2];
  /* 0x44 */ u16 ringCount;
  /* 0x46 */ u8 filler46[2];
  /* 0x48 */ u16 noRingsBlink;
  /* 0x4A */ u8 filler4A[6];
};

/** The byte of the save the HUD reads as the time limit being off, 0x1A in the original. */
#define SAVE_TIME_LIMIT_OFF (gLoadedSaveGame.language)

/** The HUD's pictures as UI characters: the rings' blink when there are none, and the HUD's labels. */
extern const char gUnknown_08658070[];
extern const char gUnknown_08658074[];
/** The time's tables: each minute's first frame as seconds and frames, and each value's two digits. */
extern const s16 gUnknown_08657FE0[];
extern const u16 gUnknown_0865805A[];
extern const u8 gUnknown_08657EF0[];
extern const u8 gUnknown_08657F68[];

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

void UiDrawTextFade(const char *text, struct GameOverB *box);
void Task_StageHudMain(void);
void StageHudDrawTimer(u32 courseTime);
void StageHudDrawCounters(void);
void CreateStageHud(void);
void LoadStageHudGfx(void);

/** Task_StageHudMain, 0x080536B0: the HUD's labels and the life counter's face, the rings', score's, time's and
 *  lives' digits worked out and drawn, and the timer's tick as the time runs out. */
void Task_StageHudMain(void) {
  struct GameOverB box;
  struct StageHud *hud;
  u8 *digits;
  s32 value;
  s32 tens;
  s32 i;
#ifdef MATCHING
  // the original's compiler kept the count of lives in r1 and their digit in r0
  register u32 count asm("r1");
  register s32 lives asm("r0");
#else
  u32 count;
  s32 lives;
#endif

  box.qUnkA = -2;
  box.unkC = -1;
  box.unkE = 1;
  box.unk8 = 24;
  box.unk10 = 3;
  box.unk12 = 6;
  box.unk16 = 1;
  TIME(0x080536B0, 0x080536DC, 0x08053099u);
  UiDrawTextFade(gUnknown_08658074, &box);

  if (gGameMode == 0) {
    box.unkC = 144;
    box.qUnkA = 2;
    box.unk10 = 1;
    box.unk12 = gSelectedCharacter;
    TIME(0x080536DE, 0x08053702, 0x08053099u, IW, IW);
    UiDrawTextFade(gUnknown_08658074, &box);
  } else {
    TIME(0x080536DE, 0x080536E4, 0x08053705u, IW);
  }

  hud = TASK_DATA(gCurTask);
  if (gUnknown_03004FEC > 999) {
    hud->rings[0] = 0x29;
    hud->rings[1] = 0x29;
    hud->rings[2] = 0x29;
    TIME(0x08053704, 0x08053722, 0x08053769u, IW, IW, IW, IW, IW, IW);
  } else {
    TIME(0x08053704, 0x08053718, 0x08053741u, IW, IW, IW);
    TIME(0x08053740, 0x08053742, 0x08053745u, IW);
    value = gUnknown_03004FEC;
    for (i = 0; i < 3; i++) {
      TIME(0x08053744, 0x0805374A, 0x080997E5u);
      HUD_DIV_TIME(value, 10);
      tens = Div(value, 10);
      hud->rings[2 - i] = value - ((tens << 3) + (tens << 1)) + 0x20;
      value = tens;
      TIME(0x0805374C, 0x08053766, i + 1 <= 2 ? 0x08053745u : 0x08053769u, IW);
    }
  }

  *(u16 *)((u8 *)TASK_DATA(gCurTask) + 0x44) = gUnknown_03004FEC;
  digits = (u8 *)TASK_DATA(gCurTask) + 0x10;
  digits[9] = 0;

  value = gUnknown_03005030;
  TIME(0x08053768, 0x08053788, 0x0805378Bu, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  for (i = 8; i >= 0; i--) {
    TIME(0x0805378A, 0x08053790, 0x080997E5u);
    HUD_DIV_TIME(value, 10);
    tens = Div(value, 10);
    digits[i] = value - ((tens << 3) + (tens << 1)) + 0x20;
    value = tens;
    TIME(0x08053792, 0x080537A8, i - 1 >= 0 ? 0x0805378Bu : 0x080537ABu, IW);
  }

  TIME(0x080537AA, 0x080537B0, 0x08053A5Du, IW);
  StageHudDrawTimer(gUnknown_03005034);

  digits = (u8 *)TASK_DATA(gCurTask) + 0x30;
  lives = gUnknown_03005024;
  count = lives;
  if (count > 9) {
    lives = 0x29;
    TIME(0x080537B2, 0x080537C8, 0x080537F7u, IW, IW, IW);
  } else if (count != 0) {
    lives += 0x1F;
    TIME(0x080537B2, 0x080537C4, 0x080537EDu, IW, IW, IW);
    TIME(0x080537EC, 0x080537F2, 0x080537F7u);
  } else {
    lives = 0x20;
    TIME(0x080537B2, 0x080537C4, 0x080537EDu, IW, IW, IW);
    TIME(0x080537EC, 0x080537EE, 0x080537F5u);
    TIME(0x080537F4, 0x080537F4, 0x080537F7u);
  }
  *digits = lives;

  TIME(0x080537F6, 0x080537FA, 0x08053B79u, IW);
  StageHudDrawCounters();

  if (SAVE_TIME_LIMIT_OFF != 1 || gGameMode != 0) {
    if (SAVE_TIME_LIMIT_OFF != 1) {
      TIME(0x080537FC, 0x08053802, 0x0805380Du, IW);
    } else {
      TIME(0x080537FC, 0x0805380A, 0x0805380Du, IW, IW);
    }
    if (gStageFlags & 4) {
      // the time counts down: a tick each second of its last twenty
      if (gUnknown_03005034 < 1200) {
        TIME(0x0805380C, 0x08053828, 0x080997E9u, IW, IW);
        HUD_DIV_TIME(gUnknown_03005034, 60);
        if (Mod(gUnknown_03005034, 60) == 0 && gUnknown_03005034 != 0) {
          TIME(0x0805382A, 0x08053838, 0x080977E5u, IW);
          m4aSongNumStart(139);
          TIME(0x0805383A, 0x0805383A, 0x08053875u);
        } else {
          TIME(0x0805382A, 0x08053832, 0x08053875u, IW);
        }
      } else {
        TIME(0x0805380C, 0x08053820, 0x08053875u, IW, IW);
      }
    } else if (gUnknown_03005034 > 34800) {
      // the time counts up: a tick each second of the twenty before ten minutes
      TIME(0x0805380C, 0x08053816, 0x08053851u, IW);
      TIME(0x08053850, 0x08053860, 0x080997E9u, IW);
      HUD_DIV_TIME(gUnknown_03005034, 60);
      if (Mod(gUnknown_03005034, 60) == 0 && gUnknown_03005034 < 36000) {
        TIME(0x08053862, 0x08053872, 0x080977E5u, IW);
        m4aSongNumStart(139);
      } else {
        TIME(0x08053862, 0x0805386C, 0x08053875u, IW);
      }
    } else {
      TIME(0x0805380C, 0x08053816, 0x08053851u, IW);
      TIME(0x08053850, 0x08053858, 0x08053875u, IW);
    }
  } else {
    TIME(0x080537FC, 0x0805380A, 0x08053875u, IW, IW);
  }
  TIME(0x08053874, 0x0805387A, BACK);
}

/** StageHudDrawTimer, 0x08053A5C: the time's digits for the frames given, red for sixteen frames in each thirty-two
 *  of the last minute, all nines once ten minutes have gone, and its two colons. */
void StageHudDrawTimer(u32 courseTime) {
  struct StageHudDigits *digits = &((struct StageHud *)TASK_DATA(gCurTask))->digits;
  s16 red;
  s32 seconds;
  s32 minutes;
  s32 frames;

  if (gStageFlags & 4) {
    if (gUnknown_03005034 < 3600 && (gUnknown_03005120 & 0x10)) {
      TIME(0x08053A5C, 0x08053A82, 0x08053AA5u, IW, IW, IW, IW);
      TIME(0x08053AA4, 0x08053AB0, 0x08053AB3u, IW);
      red = 11;
    } else if (gUnknown_03005034 < 3600) {
      TIME(0x08053A5C, 0x08053A82, 0x08053AA5u, IW, IW, IW, IW);
      TIME(0x08053AA4, 0x08053AAE, 0x08053AB3u, IW);
      red = 0;
    } else {
      TIME(0x08053A5C, 0x08053A80, 0x08053AB3u, IW, IW, IW, IW);
      red = 0;
    }
  } else {
    TIME(0x08053A5C, 0x08053A74, 0x08053A99u, IW, IW, IW);
    if (gUnknown_03005034 > 32400 && (gUnknown_03005120 & 0x10)) {
      TIME(0x08053A98, 0x08053AB0, 0x08053AB3u, IW, IW);
      red = 11;
    } else if (gUnknown_03005034 > 32400) {
      TIME(0x08053A98, 0x08053AAE, 0x08053AB3u, IW, IW);
      red = 0;
    } else {
      TIME(0x08053A98, 0x08053AA2, 0x08053AB3u, IW);
      red = 0;
    }
  }

  if (SAVE_TIME_LIMIT_OFF == 1 && gGameMode == 0) {
    TIME(0x08053AB2, 0x08053AC2, 0x08053AC5u, IW, IW);
    red = 0;
  } else if (SAVE_TIME_LIMIT_OFF == 1) {
    TIME(0x08053AB2, 0x08053AC0, 0x08053AC5u, IW, IW);
  } else {
    TIME(0x08053AB2, 0x08053AB8, 0x08053AC5u, IW);
  }

  if (courseTime >= 36000) {
    digits->unk6 = red + 0x29;
    digits->unk5 = red + 0x29;
    digits->unk3 = red + 0x29;
    digits->unk2 = red + 0x25;
    digits->unk0 = red + 0x29;
    TIME(0x08053AC4, 0x08053ADC, 0x08053B5Bu, IW, IW, IW, IW, IW);
  } else {
    TIME(0x08053AC4, 0x08053AC8, 0x08053AF9u);
    TIME(0x08053AF8, 0x08053AFE, 0x080997E5u);
    HUD_DIV_TIME(courseTime, 60);
    seconds = Div(courseTime, 60);
    TIME(0x08053B00, 0x08053B06, 0x080997E5u);
    HUD_DIV_TIME(seconds, 60);
    minutes = Div(seconds, 60);
    seconds -= gUnknown_08657FE0[minutes];
    frames = courseTime - gUnknown_08657FE0[seconds];
    frames -= gUnknown_0865805A[minutes];
    frames *= 2;
    digits->unk6 = red + gUnknown_08657EF0[frames + 1];
    digits->unk5 = red + gUnknown_08657EF0[frames];
    digits->unk3 = red + gUnknown_08657F68[seconds * 2 + 1];
#ifdef MATCHING
    {
      // the original's compiler kept the tens of the seconds' address in r1
      register const u8 *tens asm("r1") = &gUnknown_08657F68[seconds * 2];
      digits->unk2 = red + *tens;
    }
#else
    digits->unk2 = red + gUnknown_08657F68[seconds * 2];
#endif
    digits->unk0 = red + gUnknown_08657F68[minutes * 2 + 1];
    TIME(0x08053B08, 0x08053B58, 0x08053B5Bu,
         ROM, ROM, ROM, ROM, IW, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  }

  digits->unk1 = red + 0x2A;
  digits->unk4 = red + 0x2A;
  TIME(0x08053B5A, 0x08053B66, BACK, IW, IW);
}

/** StageHudDrawCounters, 0x08053B78: draws the rings' digits, blinking when there are none, the score with no
 *  leading blanks, the time, and the lives in a game of one. */
void StageHudDrawCounters(void) {
  struct StageHud *hud = TASK_DATA(gCurTask);
  const u8 *text = hud->rings;
  u8 blink = hud->noRingsBlink;
  struct GameOverB box;
  u8 i;
  s32 shown;

  box.unkC = 5;
  box.unk12 = 6;
  box.unk8 = 16;
  box.unk10 = 0;
  box.unk16 = 1;

  if (gUnknown_03004FEC <= 9) {
    box.qUnkA = 9;
    box.unkE = 1;
    TIME(0x08053B78, 0x08053BBC, 0x08053BBFu, IW, IW, IW, IW);
    if (gUnknown_03004FEC == 0) {
      u8 next = blink + 1;
      TIME(0x08053BBE, 0x08053BDE, 0x08053099u, IW, IW);
      UiDrawTextFade(&gUnknown_08658070[blink >> 3], &box);
      ((struct StageHud *)TASK_DATA(gCurTask))->noRingsBlink = next % 32u;
      TIME(0x08053BE0, 0x08053BEE, 0x08053C39u, IW, IW, IW);
    } else {
      TIME(0x08053BBE, 0x08053BCC, 0x08053C01u, IW, IW);
      TIME(0x08053C00, 0x08053C02, 0x08053C1Bu);
      TIME(0x08053C1A, 0x08053C20, 0x08053099u);
      UiDrawTextFade((const char *)&hud->rings[2], &box);
      TIME(0x08053C22, 0x08053C22, 0x08053C39u);
    }
  } else if (gUnknown_03004FEC <= 99) {
    box.qUnkA = 5;
    box.unkE = 2;
    TIME(0x08053B78, 0x08053BC0, 0x08053C09u, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    TIME(0x08053C08, 0x08053C20, 0x08053099u, IW, IW);
    UiDrawTextFade((const char *)&hud->rings[1], &box);
    TIME(0x08053C22, 0x08053C22, 0x08053C39u);
  } else {
    box.qUnkA = 1;
    box.unkE = 3;
    TIME(0x08053B78, 0x08053BC0, 0x08053C09u, IW, IW, IW, IW);
    TIME(0x08053C08, 0x08053C0A, 0x08053C29u);
    TIME(0x08053C28, 0x08053C36, 0x08053099u, IW, IW);
    UiDrawTextFade((const char *)&hud->rings[0], &box);
  }

  text += 0x10;
  box.unkC = -2;
  TIME(0x08053C38, 0x08053C48, text[0] == 0x20 ? 0x08053C4Bu : 0x08053C5Du, IW);
  for (i = 0; i < 10; i++) {
    if (text[i] != 0x20) break;
    if (i + 1 < 10) {
      TIME(0x08053C4A, 0x08053C5A, text[i + 1] == 0x20 ? 0x08053C4Bu : 0x08053C5Du, IW);
    } else {
      TIME(0x08053C4A, 0x08053C52, 0x08053C5Du);
    }
  }

  if (gUnknown_03005030 != 0) {
    shown = 9 - i;
    box.unkE = shown;
    box.qUnkA = 81 - shown * 8;
    TIME(0x08053C5C, 0x08053C7A, 0x08053099u, IW);
    UiDrawTextFade((const char *)&text[i], &box);
    TIME(0x08053C7C, 0x08053C7C, 0x08053C99u);
  } else {
    box.unkE = 1;
    box.qUnkA = 73;
    TIME(0x08053C5C, 0x08053C60, 0x08053C89u, IW);
    TIME(0x08053C88, 0x08053C96, 0x08053099u);
    UiDrawTextFade(gUnknown_08658074, &box);
  }

  text += 0x10;
  box.qUnkA = 25;
  box.unkC = 12;
  box.unkE = 7;
  TIME(0x08053C98, 0x08053CAC, 0x08053099u);
  UiDrawTextFade((const char *)text, &box);

  if (gGameMode == 0) {
    text += 0x10;
    box.qUnkA = 22;
    box.unkC = 143;
    box.unkE = 1;
    TIME(0x08053CAE, 0x08053CCA, 0x08053099u, IW);
    UiDrawTextFade((const char *)text, &box);
  } else {
    TIME(0x08053CAE, 0x08053CB4, 0x08053CCDu, IW);
  }
  TIME(0x08053CCC, 0x08053CD8, BACK);
}

/** CreateStageHud, 0x08054170: the HUD's task, with the time's two colons, then its pictures. */
void CreateStageHud(void) {
  struct Task *t = NULL;
  struct StageHud *hud;
  struct StageHudDigits *digits = NULL;

  t = TaskCreate(CODE(Task_StageHudMain), sizeof(struct StageHud), 0x2180, 0, NULL);
  hud = TASK_DATA(t);
  hud->unk40 = 0;
  hud = TASK_DATA(t);
  digits = &hud->digits;
  digits->unk1 = 42;
  digits->unk4 = 42;
#ifndef MATCHING
  // with the bugs fixed the blink of the rings' zero starts from its first frame, where the cartridge never sets it
  // and starts with whatever its memory held (game.js, the HUD made after the title card)
  if (sa_fixes_on()) {
    hud->noRingsBlink = 0;
  }
#endif

  UiGfxStackInit();
  LoadStageHudGfx();
}

/** LoadStageHudGfx, 0x08053888: the HUD's pictures go to video memory: two of the rings' and time's digits, the life
 *  counter of the character played, and the rings' picture. */
void LoadStageHudGfx(void) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = 0;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[0].tiles + 0x1C00;
  gfx.palette = gUiGraphics[0].palette;
  gfx.vramC = (u8 *)0x06010D40;
  gfx.tilesSize = 0x2C0;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[0].unk8;
  gfx.unk0.unk8 = gUiGraphics[0].unkC;
  gfx.unk0.unk9 = gUiGraphics[0].unk10;
  gfx.unk0.unkA = gUiGraphics[0].unk14;
  gfx.unk0.unkB = gUiGraphics[0].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[0].tiles + 0x400;
  gfx.palette = gUiGraphics[0].palette;
  gfx.vramC = (u8 *)0x06010A80;
  gfx.tilesSize = 0x2C0;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[0].unk8;
  gfx.unk0.unk8 = gUiGraphics[0].unkC;
  gfx.unk0.unk9 = gUiGraphics[0].unk10;
  gfx.unk0.unkA = gUiGraphics[0].unk14;
  gfx.unk0.unkB = gUiGraphics[0].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = gSelectedCharacter + 1;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 128;
  gfx.paletteSize = 32;
  gfx.unk28 = gSelectedCharacter;
  gfx.vramC = (u8 *)0x06010800;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 5;
  gfx.unk2B = 3;
  gfx.tiles = gUiGraphics[5].tiles;
  gfx.palette = gUiGraphics[5].palette;
  gfx.tilesSize = 0x200;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = (u8 *)0x06010880;
  gfx.unk2A = 9;
  gfx.unk0.unk4 = gUiGraphics[5].unk8;
  gfx.unk0.unk8 = gUiGraphics[5].unkC;
  gfx.unk0.unk9 = gUiGraphics[5].unk10;
  gfx.unk0.unkA = gUiGraphics[5].unk14;
  gfx.unk0.unkB = gUiGraphics[5].unk18;
  sub_80528AC(&gfx);
}

// The language's screen, at a first start and from the options.
#include "animation.h"
#include "background.h"
#include "core.h"
#include "keys.h"
#include "save.h"
#include "screen.h"
#include "task.h"
#include "time.h"

#define SE_SELECT 106
#define SE_MENU_CURSOR_MOVE 108
#define TM_LANGUAGE_BEHIND 349
#define TM_LANGUAGE_FRAME 350

struct Point {
  s32 x;
  s32 y;
};
struct PointOnScreen {
  u16 x;
  u16 y;
};

/** One of the screen's pictures: its animation, and how many tiles it has. */
struct ScreenPicture {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x04 */ u32 numTiles;
};

/** The screen, as its task keeps it. */
struct LanguageScreen {
  /* 0x000 */ u8 language;       // the one the save had
  /* 0x004 */ u8 *active;        // for the options: whether this is the screen that's up, and NULL at a first start
  /* 0x008 */ u8 done;
  /* 0x009 */ u8 unk9;
  /* 0x00A */ s16 selected;
  /* 0x00C */ s16 *chosen;       // for the options: where the language chosen goes, and NULL at a first start
  /* 0x010 */ u8 filler10[4];
  /* 0x014 */ struct Point languageAt[NUM_LANGUAGES];
  /* 0x044 */ struct Point confirmAt;
  /* 0x04C */ struct Point wasAt;
  /* 0x054 */ struct PointOnScreen titleAt;
  /* 0x058 */ struct Point behindAt;
  /* 0x060 */ u8 *tiles;         // where the next sprite's tiles go in video memory
  /* 0x064 */ struct Sprite languages[NUM_LANGUAGES];
  /* 0x154 */ struct Sprite confirm;
  /* 0x17C */ struct Sprite cursor;
  /* 0x1A4 */ struct Sprite title;
  /* 0x1CC */ struct Background frame;
  /* 0x20C */ struct Background behind;
};

extern const u16 sLanguageScreenPalette[256];
extern const struct ScreenPicture sLanguageScreenCursor;
extern const struct ScreenPicture sLanguageScreenOptionsConfirm[NUM_LANGUAGES];
extern const struct ScreenPicture sLanguageScreenConfirm[2];
extern const struct ScreenPicture sLanguageScreenLanguages[NUM_LANGUAGES];
extern const struct ScreenPicture sLanguageScreenTitles[NUM_LANGUAGES];

void Task_LanguageScreen(void);
void TaskDestructor_LanguageScreen(struct Task *t);
void LanguageScreenCreateSprites(struct LanguageScreen *screen);
void LanguageScreenCreateBackgrounds(struct LanguageScreen *screen);
void LanguageScreenShowLanguages(struct LanguageScreen *screen);
void LanguageScreenShowConfirm(struct LanguageScreen *screen);
void LanguageScreenShowTitle(struct LanguageScreen *screen);
void LanguageScreenShowCursor(struct LanguageScreen *screen);
void LanguageScreenPlaceAll(struct LanguageScreen *screen);
void CreateNameEntryScreen(u8 from);
s32 UpdateSpriteAnimation(struct Sprite *s);
void DisplaySprite(struct Sprite *s);

/** CreateLanguageScreen, 0x0808F82C: the language's screen, with the save's language selected. At a first start
 *  `chosen` is NULL, and the screen makes its own backgrounds and colours. From the options it says where the language
 *  chosen goes, and the screen slides in over theirs. */
void CreateLanguageScreen(s16 selected, u8 *tiles, s16 *chosen, u8 *active) {
  u8 i;
  struct LanguageScreen *screen;
  struct Task *t;

  TIME(0x0808F82C, 0x0808F854, 0x080BCB6D);
  t = TaskCreate(CODE(Task_LanguageScreen), sizeof(struct LanguageScreen), 0x100, 0, CODE(TaskDestructor_LanguageScreen));

  TIME(0x0808F856, 0x0808F85C, chosen == NULL ? 0x0808F85F : 0x0808F867);
  if (chosen == NULL) {
    gBgScrollRegs[1][0] = 0;
    gBgScrollRegs[1][1] = -10;
    TIME(0x0808F85E, 0x0808F864, 0x0808F867, IW, IW);
  }

  screen = TASK_DATA(t);
  screen->active = active;
  screen->selected = selected;
  screen->chosen = chosen;
  screen->done = 0;

  TIME(0x0808F866, 0x0808F892, 0x0808F895, IW, IW, IW, IW, IW);
  for (i = 0; i < NUM_LANGUAGES; i++) {
    screen->languageAt[i].x = 40 - gBgScrollRegs[1][0];
    screen->languageAt[i].y = 38 - gBgScrollRegs[1][1];
    TIME(0x0808F894, 0x0808F8BA, i < NUM_LANGUAGES - 1 ? 0x0808F895 : 0x0808F8BD, IW, IW, IW, IW);
  }

  screen->confirmAt.x = -gBgScrollRegs[1][0];
  screen->confirmAt.y = -gBgScrollRegs[1][1];
  screen->titleAt.x = -gBgScrollRegs[1][0] + 100;
  screen->titleAt.y = -gBgScrollRegs[1][1];
  screen->wasAt.x = -gBgScrollRegs[1][0];
  screen->wasAt.y = -gBgScrollRegs[1][1];
  screen->tiles = tiles;
  screen->language = gLoadedSaveGame.language;
  // (at a first start the console writes this to its BIOS, which nothing changes)
#ifndef MATCHING
  if (screen->chosen != NULL)
#endif
    *screen->chosen = gLoadedSaveGame.language;
  screen->selected = gLoadedSaveGame.language;

  TIME(0x0808F8BC, 0x0808F90C, 0x0808FA45, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  LanguageScreenCreateSprites(screen);
  TIME(0x0808F90E, 0x0808F912, chosen == NULL ? 0x0808F915 : 0x0808F92F);

  if (chosen == NULL) {
    TIME(0x0808F914, 0x0808F918, 0x0808F96D);
    LanguageScreenCreateBackgrounds(screen);
    TIME(0x0808F91A, 0x0808F922, 0x080C7195);
    CpuFastSet(sLanguageScreenPalette, gObjPalette, sizeof(sLanguageScreenPalette) / 4);
    TIME(0x080C7196, 0x080C7196, BACK);
    gFlags |= 2;
    TIME(0x0808F924, 0x0808F92C, 0x0808F92F, IW, IW);
  }
  TIME(0x0808F92E, 0x0808F93C, BACK);
}

/** LanguageScreenCreateBackgrounds, 0x0808F96C: the display set for the screen, the picture that moves behind it, and
 *  its frame. */
void LanguageScreenCreateBackgrounds(struct LanguageScreen *screen) {
  gDispCnt = 0x1341;

  gBgCntRegs[0] = 0x603;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;

  {
    struct Background *bg = &screen->behind;
    bg->graphics.dest = (void *)VRAM;
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 6 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_LANGUAGE_BEHIND;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 0;
    TIME(0x0808F96C, 0x0808F9C2, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }

  gBgCntRegs[1] = 0x5E06;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = -10;

  {
    struct Background *bg = &screen->frame;
    bg->graphics.dest = (void *)(VRAM + 0x4000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 30 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_LANGUAGE_FRAME;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 30;
    bg->targetTilesY = 20;
    bg->paletteOffset = 0;
    bg->flags = 1;
    TIME(0x0808F9C4, 0x0808FA08, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }
  TIME(0x0808FA0A, 0x0808FA12, BACK);
}

/** LanguageScreenCreateSprites, 0x0808FA44: the title in the save's language, the languages' names, the words that say
 *  how to choose, and the cursor on the one selected, each with its tiles after the last one's. */
void LanguageScreenCreateSprites(struct LanguageScreen *screen) {
  u8 i;
  struct Sprite *s = &screen->title;

  s->tiles = screen->tiles;
  screen->tiles += 0x640;
  s->anim = sLanguageScreenTitles[screen->language].anim;
  s->variant = sLanguageScreenTitles[screen->language].variant;
  s->prevVariant = -1;
  s->x = screen->titleAt.x >> 8;
  s->y = screen->titleAt.y >> 8;
  s->oamFlags = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  s->hitboxes[0].index = -1;
  TIME(0x0808FA44, 0x0808FAAA, 0x080BF0C5, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0808FAAC, 0x0808FAC0, 0x0808FAC3);

  for (i = 0; i < NUM_LANGUAGES; i++) {
    struct Sprite *s = &screen->languages[i];
    s->tiles = screen->tiles;
    screen->tiles += sLanguageScreenLanguages[i].numTiles * 32;
    s->anim = sLanguageScreenLanguages[i].anim;
    s->variant = sLanguageScreenLanguages[i].variant;
    s->prevVariant = -1;
    s->x = screen->languageAt[i].x >> 8;
    s->y = screen->languageAt[i].y >> 8;
    s->oamFlags = SPRITE_OAM_ORDER(1);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    TIME(0x0808FAC2, 0x0808FB1E, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0808FB20, 0x0808FB28, i < NUM_LANGUAGES - 1 ? 0x0808FAC3 : 0x0808FB2B);
  }

  {
    struct Sprite *s = &screen->confirm;
    u16 index = screen->language ? 1 : 0;
    s->tiles = screen->tiles;
    TIME(0x0808FB2A, 0x0808FB40, screen->chosen == NULL ? 0x0808FB43 : 0x0808FB65, IW, IW, IW, IW);
    if (screen->chosen == NULL) {
      screen->tiles += 42 * 32;
      s->anim = sLanguageScreenConfirm[index].anim;
      s->variant = sLanguageScreenConfirm[index].variant;
      TIME(0x0808FB42, 0x0808FB56, 0x0808FB81, IW, IW, ROM, IW);
    } else {
      screen->tiles += 45 * 32;
      s->anim = sLanguageScreenOptionsConfirm[screen->language].anim;
      s->variant = sLanguageScreenOptionsConfirm[screen->language].variant;
      TIME(0x0808FB64, 0x0808FB7E, 0x0808FB81, IW, IW, IW, ROM, IW, IW);
    }
    s->prevVariant = -1;
    s->x = screen->confirmAt.x >> 8;
    s->y = screen->confirmAt.y >> 8;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    TIME(0x0808FB80, 0x0808FBB4, 0x080BF0C5, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
  }

  {
    struct Sprite *s = &screen->cursor;
    s->tiles = screen->tiles;
    screen->tiles += sLanguageScreenCursor.numTiles * 32;
    s->anim = sLanguageScreenCursor.anim;
    s->variant = sLanguageScreenCursor.variant;
    s->prevVariant = -1;
    s->x = screen->languageAt[screen->selected].x - 1;
    s->y = screen->languageAt[screen->selected].y + ((u16)screen->selected * 0x10) + 1;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    TIME(0x0808FBB6, 0x0808FC0C, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
  }

  gDispCnt |= DISPCNT_WIN0_ON;

  gWinRegs[0] = DISPLAY_WIDTH;
  gWinRegs[2] = DISPLAY_HEIGHT;
  gWinRegs[4] |= 0x3F;
  gWinRegs[5] |= 0x1F;
  gBldRegs.bldCnt = 0x3FFF;
  gBldRegs.bldY = 0;
  TIME(0x0808FC0E, 0x0808FC4A, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** Task_LanguageScreen, 0x0808FC64: the screen's frame. Up and down choose a language, and A or Start keeps it and
 *  goes on to the name entry, at a first start, where the picture behind moves. From the options the screen ends when
 *  it has slid out. */
void Task_LanguageScreen(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);

  TIME(0x0808FC64, 0x0808FC76, 0x0808FF8D, IW, IW);
  LanguageScreenPlaceAll(screen);
#ifndef MATCHING
  TIME(0x0808FC78, 0x0808FC80, gBgScrollRegs[1][0] == 0 ? 0x0808FC83 : 0x0808FCD1, IW);
  if (gBgScrollRegs[1][0] == 0) TIME(0x0808FC82, 0x0808FC8C, ((A_BUTTON | START_BUTTON) & gPressedKeys) ? 0x0808FC8F : 0x0808FCD1, IW);
#endif

  if (gBgScrollRegs[1][0] == 0 && ((A_BUTTON | START_BUTTON) & gPressedKeys)) {
    TIME(0x0808FC8E, 0x0808FC92, 0x080BA1F5);
    m4aSongNumStart(SE_SELECT);
    TIME(0x0808FC94, 0x0808FC98, screen->chosen == NULL ? 0x0808FC9B : 0x0808FCD1, IW);

    if (screen->chosen == NULL) {
      gLoadedSaveGame.language = (u8)(u16)screen->selected;
      TIME(0x0808FC9A, 0x0808FCA8, 0x0809198D, IW, IW);
      CreateNameEntryScreen(0);
      TIME(0x0808FCAA, 0x0808FCAE, 0x080BCC05, IW);
      TaskDestroy(gCurTask);
      screen->done = 1;
      // (as the screen's start does, this writes to the BIOS)
#ifndef MATCHING
      if (screen->active != NULL)
#endif
        *screen->active = 0;
      TIME(0x0808FCB0, 0x0808FCB8, 0x0808FDB5, IW, IW, IW);
      TIME(0x0808FDB4, 0x0808FDB8, BACK);
      return;
    }
  }

#ifndef MATCHING
  TIME(0x0808FCD0, 0x0808FCDE, gBgScrollRegs[1][0] <= -200 ? 0x0808FCE1 : 0x0808FD05, IW);
  if (gBgScrollRegs[1][0] <= -200) TIME(0x0808FCE0, 0x0808FCE8, screen->wasAt.x <= -gBgScrollRegs[1][0] ? 0x0808FCEB : 0x0808FD05, IW, IW);
#endif
  if (gBgScrollRegs[1][0] <= -200 && screen->wasAt.x <= -gBgScrollRegs[1][0]) {
    *screen->active = 0;
    TIME(0x0808FCEA, 0x0808FCF6, 0x080BCC05, IW, IW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0808FCF8, 0x0808FCF8, 0x0808FDB5);
    TIME(0x0808FDB4, 0x0808FDB8, BACK);
    return;
  }

  screen->wasAt.x = 0 - gBgScrollRegs[1][0];
#ifndef MATCHING
  TIME(0x0808FD04, 0x0808FD12, gBgScrollRegs[1][0] == 0 ? 0x0808FD15 : 0x0808FD79, IW, IW, IW);
  if (gBgScrollRegs[1][0] == 0) {
    int active = screen->active == NULL || *screen->active != 0;
    TIME(0x0808FD14, 0x0808FD1A, active ? 0x0808FD1D : 0x0808FD79, IW, IW);
    if (active) TIME(0x0808FD1C, 0x0808FD26, ((DPAD_UP | DPAD_DOWN) & gRepeatedKeys) ? 0x0808FD29 : 0x0808FD79, IW);
  }
#endif
  // (and at a first start this reads the BIOS, which gives what it ran last, never 0)
  if (gBgScrollRegs[1][0] == 0 &&
#ifdef MATCHING
      *screen->active != 0 &&
#else
      (screen->active == NULL || *screen->active != 0) &&
#endif
      ((DPAD_UP | DPAD_DOWN) & gRepeatedKeys)) {
    TIME(0x0808FD28, 0x0808FD2C, 0x080BA1F5);
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    TIME(0x0808FD2E, 0x0808FD3A, (DPAD_UP & gRepeatedKeys) ? 0x0808FD3D : 0x0808FD55, IW);
    if (DPAD_UP & gRepeatedKeys) {
      TIME(0x0808FD3C, 0x0808FD44, screen->selected == 0 ? 0x0808FD47 : 0x0808FD51, IW, IW);
      if (screen->selected == 0) {
        screen->selected = NUM_LANGUAGES - 1;
        TIME(0x0808FD46, 0x0808FD48, 0x0808FD6D);
      } else {
        screen->selected -= 1;
        TIME(0x0808FD50, 0x0808FD52, 0x0808FD6D);
      }
      TIME(0x0808FD6C, 0x0808FD6C, 0x0808FD6F, IW);
    } else {
      TIME(0x0808FD54, 0x0808FD5A, (DPAD_DOWN & gRepeatedKeys) ? 0x0808FD5D : 0x0808FD6F);
      if (DPAD_DOWN & gRepeatedKeys) {
        TIME(0x0808FD5C, 0x0808FD64, screen->selected == NUM_LANGUAGES - 1 ? 0x0808FD67 : 0x0808FD6B, IW, IW);
        if (screen->selected == NUM_LANGUAGES - 1) {
          screen->selected = 0;
          TIME(0x0808FD66, 0x0808FD68, 0x0808FD6F, IW);
        } else {
          screen->selected += 1;
          TIME(0x0808FD6A, 0x0808FD6C, 0x0808FD6F, IW);
        }
      }
    }
    TIME(0x0808FD6E, 0x0808FD72, screen->chosen != NULL ? 0x0808FD75 : 0x0808FD7F, IW);
    if (screen->chosen != NULL) {
      *screen->chosen = (s16)(u16)screen->selected;
      TIME(0x0808FD74, 0x0808FD76, 0x0808FD79, IW, IW);
      TIME(0x0808FD78, 0x0808FD7C, 0x0808FD9D, IW);
    }
  }
#ifndef MATCHING
  else TIME(0x0808FD78, 0x0808FD7C, screen->chosen == NULL ? 0x0808FD7F : 0x0808FD9D, IW);
#endif

  if (screen->chosen == NULL) {
    screen->behindAt.x += 0x180;
    screen->behindAt.y -= 0x180;
    gBgScrollRegs[0][0] = screen->behindAt.x >> 8;
    gBgScrollRegs[0][1] = screen->behindAt.y >> 8;
    TIME(0x0808FD7E, 0x0808FD9A, 0x0808FD9D, IW, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x0808FD9C, 0x0808FDA0, 0x0808FDC5);
  LanguageScreenShowLanguages(screen);
  TIME(0x0808FDA2, 0x0808FDA6, 0x0808FEBD);
  LanguageScreenShowTitle(screen);
  TIME(0x0808FDA8, 0x0808FDAC, 0x0808FE4D);
  LanguageScreenShowConfirm(screen);
  TIME(0x0808FDAE, 0x0808FDB2, 0x0808FF09);
  LanguageScreenShowCursor(screen);
  TIME(0x0808FDB4, 0x0808FDB8, BACK);
}

/** LanguageScreenShowLanguages, 0x0808FDC4: the languages' names, one under the other, the one chosen in its own
 *  colours. */
void LanguageScreenShowLanguages(struct LanguageScreen *screen) {
  struct Sprite *s;
  u8 i;
  u8 chosen;

  TIME(0x0808FDC4, 0x0808FDD4, screen->chosen == NULL ? 0x0808FDD7 : 0x0808FDDB, IW);
  if (screen->chosen == NULL) {
    chosen = screen->selected;
    TIME(0x0808FDD6, 0x0808FDD8, 0x0808FDDD, IW);
  } else {
    chosen = *screen->chosen;
    TIME(0x0808FDDA, 0x0808FDDA, 0x0808FDDD, IW);
  }
  TIME(0x0808FDDC, 0x0808FDEC, 0x0808FDEF);

  for (i = 0; i < NUM_LANGUAGES; i++) {
    s = &screen->languages[i];
    s->anim = sLanguageScreenLanguages[i].anim;
    s->variant = sLanguageScreenLanguages[i].variant;
    s->x = screen->languageAt[i].x;
    s->y = screen->languageAt[i].y + i * 0x10;
    TIME(0x0808FDEE, 0x0808FE1A, i != chosen ? 0x0808FE1D : 0x0808FE25, ROM, IW, ROM, IW, IW, IW, IW, IW);
    if (i != chosen) {
      s->palId = 1;
      TIME(0x0808FE1C, 0x0808FE1E, 0x0808FE27);
    } else {
      s->palId = 0;
      TIME(0x0808FE24, 0x0808FE24, 0x0808FE27);
    }
    TIME(0x0808FE26, 0x0808FE2C, 0x080BF0C5, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0808FE2E, 0x0808FE32, 0x080BFFB5);
    DisplaySprite(s);
    TIME(0x0808FE34, 0x0808FE3C, i < NUM_LANGUAGES - 1 ? 0x0808FDEF : 0x0808FE3F);
  }
  TIME(0x0808FE3E, 0x0808FE4A, BACK);
}

/** LanguageScreenShowConfirm, 0x0808FE4C: the words that say how to choose, in the language chosen. */
void LanguageScreenShowConfirm(struct LanguageScreen *screen) {
  struct Sprite *s;
  u8 chosen;
  u8 index;

  TIME(0x0808FE4C, 0x0808FE54, screen->chosen == NULL ? 0x0808FE57 : 0x0808FE5B, IW);
  if (screen->chosen == NULL) {
    chosen = screen->selected;
    TIME(0x0808FE56, 0x0808FE58, 0x0808FE5D, IW);
  } else {
    chosen = *screen->chosen;
    TIME(0x0808FE5A, 0x0808FE5A, 0x0808FE5D, IW);
  }
  index = chosen ? 1 : 0;
  s = &screen->confirm;
  TIME(0x0808FE5C, 0x0808FE6C, screen->chosen == NULL ? 0x0808FE6F : 0x0808FE81, IW);
  if (screen->chosen == NULL) {
    s->anim = sLanguageScreenConfirm[index].anim;
    s->variant = sLanguageScreenConfirm[index].variant;
    TIME(0x0808FE6E, 0x0808FE78, 0x0808FE99, ROM, IW);
  } else {
    s->anim = sLanguageScreenOptionsConfirm[*screen->chosen].anim;
    s->variant = sLanguageScreenOptionsConfirm[*screen->chosen].variant;
    TIME(0x0808FE80, 0x0808FE96, 0x0808FE99, IW, ROM, IW, IW, IW);
  }
  s->x = screen->confirmAt.x;
  s->y = screen->confirmAt.y;
  TIME(0x0808FE98, 0x0808FEA8, 0x080BF0C5, ROM, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0808FEAA, 0x0808FEAE, 0x080BFFB5);
  DisplaySprite(s);
  TIME(0x0808FEB0, 0x0808FEB4, BACK);
}

/** LanguageScreenShowTitle, 0x0808FEBC: the screen's title, in the language chosen. */
void LanguageScreenShowTitle(struct LanguageScreen *screen) {
  struct Sprite *s;
  u8 language;
  s16 *chosen = screen->chosen;

  TIME(0x0808FEBC, 0x0808FEC4, chosen == NULL ? 0x0808FEC7 : 0x0808FECB, IW);
  if (chosen == NULL) {
    language = screen->selected;
    TIME(0x0808FEC6, 0x0808FEC8, 0x0808FECD, IW);
  } else {
    language = *chosen;
    TIME(0x0808FECA, 0x0808FECA, 0x0808FECD, IW);
  }

  s = &screen->title;
  s->anim = sLanguageScreenTitles[language].anim;
  s->variant = sLanguageScreenTitles[language].variant;
  s->x = (s16)screen->titleAt.x;
  s->y = (s16)screen->titleAt.y;
  TIME(0x0808FECC, 0x0808FEF4, 0x080BF0C5, ROM, IW, ROM, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0808FEF6, 0x0808FEFA, 0x080BFFB5);
  DisplaySprite(s);
  TIME(0x0808FEFC, 0x0808FF00, BACK);
}

/** LanguageScreenShowCursor, 0x0808FF08: the cursor, around the language chosen. */
void LanguageScreenShowCursor(struct LanguageScreen *screen) {
  struct Sprite *s;

  TIME(0x0808FF08, 0x0808FF10, screen->chosen != NULL ? 0x0808FF13 : 0x0808FF4D, IW);
  if (screen->chosen != NULL) {
    s = &screen->cursor;
    s->x = screen->languageAt[*screen->chosen].x - 1;
    s->y = screen->languageAt[*screen->chosen].y + ((u16)*screen->chosen * 0x10) + 1;
    TIME(0x0808FF12, 0x0808FF48, 0x080BFFB5, IW, IW, IW, IW, IW, IW, IW, IW);
    DisplaySprite(&screen->cursor);
    TIME(0x0808FF4A, 0x0808FF4A, 0x0808FF83);
    TIME(0x0808FF82, 0x0808FF86, BACK);
    return;
  } else {
    s = &screen->cursor;
    s->x = screen->languageAt[screen->selected].x - 1;
    s->y = screen->languageAt[screen->selected].y + ((u16)screen->selected * 0x10) + 1;
    TIME(0x0808FF4C, 0x0808FF80, 0x080BFFB5, IW, IW, IW, IW, IW, IW, IW);
    DisplaySprite(s);
    TIME(0x0808FF82, 0x0808FF86, BACK);
  }
}

/** TaskDestructor_LanguageScreen, 0x0808FF88: nothing to give back when the screen ends. */
void TaskDestructor_LanguageScreen(struct Task *t) {
  TIME(0x0808FF88, 0x0808FF88, BACK);
}

/** LanguageScreenPlaceAll, 0x0808FF8C: everything on the screen placed on its frame, wherever that has slid to. */
void LanguageScreenPlaceAll(struct LanguageScreen *screen) {
  u8 i;

  TIME(0x0808FF8C, 0x0808FFB2, 0x0808FFB5, IW, IW);
  for (i = 0; i < NUM_LANGUAGES; i++) {
    screen->languageAt[i].x = 40 - gBgScrollRegs[1][0];
    screen->languageAt[i].y = 38 - gBgScrollRegs[1][1];
    TIME(0x0808FFB4, 0x0808FFCA, i < NUM_LANGUAGES - 1 ? 0x0808FFB5 : 0x0808FFCD, IW, IW);
  }

  screen->confirmAt.x = 120 - gBgScrollRegs[1][0];
  screen->confirmAt.y = 140 - gBgScrollRegs[1][1];
  screen->titleAt.x = 120 - gBgScrollRegs[1][0];
  screen->titleAt.y = 26 - gBgScrollRegs[1][1];
  TIME(0x0808FFCC, 0x08090000, BACK, IW, IW, IW, IW, IW, IW, IW, IW);
}

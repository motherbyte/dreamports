// The language's screen, at a first start and from the options.
#include "core.h"
#include "keys.h"
#include "options_screen.h"
#include "random.h"
#include "task.h"
#include "time.h"

#define TM_OPTIONS_LANGUAGE_SELECT 134
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
// everything on the screen blended towards black
#define BLEND_ALL_DARKEN 0x00FF

// in each language: the screen's title, the words on its buttons at a first start and from the options, and each
// language's own name
extern const struct ScreenText sLanguageScreenTitles[NUM_LANGUAGES];
extern const struct ScreenText sLanguageScreenEditControlsText[NUM_LANGUAGES];
extern const struct ScreenText sLanguageScreenNewControlsText[NUM_LANGUAGES];
extern const struct ScreenText sLanguageScreenOptionsText[NUM_LANGUAGES];

/** The options' screen, as far as this one reads it. */
struct OptionsScreen {
  /* 0x000 */ u8 filler0[0x35B];
  /* 0x35B */ u8 language;
  /* 0x35C */ u8 filler35C[0x428];
  /* 0x784 */ s8 state;
};
#define OPTIONS_SCREEN_STATE_ACTIVE 0

void LanguageScreenInitRegisters(struct LanguageScreen *screen);
void LanguageScreenCreateBackgroundsUI(struct LanguageScreen *screen);
void LanguageScreenCreateUI(struct LanguageScreen *screen);
void Task_LanguageScreenFadeIn(void);
void Task_LanguageScreenMain(void);
void LanguageScreenHandleLanguageChanged(void);
void LanguageScreenRenderUI(void);
void LanguageScreenHandleExit(void);
void Task_LanguageScreenFadeOutAndExit(void);
void ReseedRng(void);
s32 MaxSpriteSize(const struct ScreenText *text, s8 length);
void DisplaySprite(struct Sprite *s);

/** CreateNewProfileScreen, 0x08063940: the language's screen at a first start, on the language the save has. */
void CreateNewProfileScreen(void) {
  struct Task *t;
  struct LanguageScreen *screen;

  SHUFFLE_RNG_SEED(0x08063940, 0x08063944);

  TIME(0x0806397C, 0x0806398E, 0x080025E5);
  t = TaskCreate(CODE(Task_LanguageScreenFadeIn), sizeof(struct LanguageScreen), 0x2000, TASK_RUNS_PAUSED, NULL);
  screen = TASK_DATA(t);

  screen->optionsScreen = NULL;
  screen->menuCursor = gLoadedSaveGame->language - 1;
  screen->creatingNewProfile = TRUE;

  TIME(0x08063990, 0x080639B8, (u8)screen->menuCursor >= NUM_LANGUAGES ? 0x080639BB : 0x080639BD, IW, IW, IW, EW, IW, IW, IW);
  if ((u8)screen->menuCursor >= NUM_LANGUAGES) {
    screen->menuCursor = LANG_ENGLISH - 1;
    TIME(0x080639BA, 0x080639BA, 0x080639BD, IW);
  }

  ResetProfileScreensVram();

  TIME(0x080639BC, 0x080639CA, 0x080668A9, IW, IW);
  LanguageScreenInitRegisters(screen);
  TIME(0x080639CC, 0x080639D0, 0x0806B0AD);
  LanguageScreenCreateBackgroundsUI(screen);
  TIME(0x080639D2, 0x080639D6, 0x08066931);
  LanguageScreenCreateUI(screen);
  TIME(0x080639D8, 0x080639DE, BACK);
}

/** LanguageScreenInitRegisters, 0x080668A8: the display set for the screen, its video memory emptied, and the start of
 *  its fade in. */
void LanguageScreenInitRegisters(struct LanguageScreen *screen) {
  struct ScreenFade *fade = &screen->fade;

  gDispCnt = 0x1740;
  gBgCntRegs[0] = 0x703;
  gBgCntRegs[2] = 0x4E05;
  gBgCntRegs[3] = 0xDC0E;

  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0xFFFD;
  gBgScrollRegs[3][0] = 0;
  gBgScrollRegs[3][1] = 0;

  DMA3_FILL32(0, 0x06000000, 0x18000);

  fade->window = SCREEN_FADE_USE_WINDOW_0;
  // (the copy holds the console up from here, and the frame ends in it)
  TIME(0x080668A8, 0x080668F2, 0x080668F5, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, DMA3, IW);
  fade->flags = SCREEN_FADE_FLAG_DARKEN | SCREEN_FADE_FLAG_2;
  fade->brightness = 0;
  fade->speed = 0x100;
  fade->bldAlpha = 0;
  fade->bldCnt = BLEND_ALL_DARKEN;

  TIME(0x080668F4, 0x08066904, 0x0802D4CD, IW, IW, IW, IW, IW);
  UpdateScreenFade(&screen->fade);
  TIME(0x08066906, 0x0806690A, BACK);
}

/** LanguageScreenCreateUI, 0x08066930: the title and the words on the buttons in the language chosen, the languages'
 *  names, and the frame around the one chosen. */
void LanguageScreenCreateUI(struct LanguageScreen *screen) {
  s16 selected = screen->menuCursor;
  struct Sprite *headerFooter = screen->headerFooter;
  struct Sprite *option = screen->languageOptions;
  struct Sprite *outline = &screen->optionOutline;
  const struct ScreenText *title = sLanguageScreenTitles;
  const struct ScreenText *optionText = sLanguageScreenOptionsText;
  const struct ScreenText *controls;
  s16 titleSize, controlsSize, i, y;

  if (screen->creatingNewProfile == FALSE) controls = sLanguageScreenEditControlsText;
  else controls = sLanguageScreenNewControlsText;

  TIME(0x08066930, 0x08066970, screen->creatingNewProfile ? 0x08066977 : 0x08066973, IW, IW);
#ifndef MATCHING
  if (!screen->creatingNewProfile) TIME(0x08066972, 0x08066974, 0x08066977);
#endif
  TIME(0x08066976, 0x0806697C, 0x0806B8D5);
  titleSize = MaxSpriteSize(title, NUM_LANGUAGES);
  TIME(0x0806697E, 0x0806698A, 0x0806B8D5);
  controlsSize = MaxSpriteSize(controls, NUM_LANGUAGES);

  title = &title[selected];
  controls = &controls[selected];

  TIME(0x0806698C, 0x080669C8, 0x0806A569, ROM, ROM);
  sub_806A568(headerFooter, RENDER_TARGET_SCREEN, titleSize, title->anim, 0x3000, 120, 26, 13, title->variant, 0);
  headerFooter++;
  TIME(0x080669CA, 0x080669F8, 0x0806A569, ROM, ROM);
  sub_806A568(headerFooter, RENDER_TARGET_SCREEN, controlsSize, controls->anim, 0x3000, 120, 138, 13, controls->variant, 0);

  TIME(0x080669FA, 0x08066A02, 0x08066A05);
  for (i = 0, y = 40; i < NUM_LANGUAGES; i++, option++, optionText++, y += 15) {
    TIME(0x08066A04, 0x08066A30, 0x0806A569, ROM, ROM, ROM);
    sub_806A568(option, RENDER_TARGET_SCREEN, optionText->tiles, optionText->anim, 0x3000, 40, y, 13, optionText->variant, 0);
    option->palId = (selected ^ i) ? 1 : 0;
    TIME(0x08066A32, 0x08066A66, i + 1 < NUM_LANGUAGES ? 0x08066A05 : 0x08066A69, IW);
  }

  TIME(0x08066A68, 0x08066A90, 0x0806A569);
  sub_806A568(outline, RENDER_TARGET_SCREEN, 63, 0x3BD, 0x3000, 38, (selected * 15) + 40, 12, 5, 0);

  // three more, whose colours alone are wanted
  TIME(0x08066A92, 0x08066AAC, 0x0806A569);
  sub_806A568(NULL, RENDER_TARGET_SCREEN, 0, 0x3C4, 0, 0, 0, 0, 0, 0);
  TIME(0x08066AAE, 0x08066AC6, 0x0806A569);
  sub_806A568(NULL, RENDER_TARGET_SCREEN, 0, 0x3C4, 0, 0, 0, 0, 1, 0);
  TIME(0x08066AC8, 0x08066ADE, 0x0806A569);
  sub_806A568(NULL, RENDER_TARGET_SCREEN, 0, 0x3C3, 0, 0, 0, 0, 12, 0);
  TIME(0x08066AE0, 0x08066AEE, BACK);
}

/** Task_LanguageScreenMain, 0x08066B0C: up and down move between the languages. At a first start A or Start keeps the
 *  one chosen; from the options A does, and B goes back without. */
void Task_LanguageScreenMain(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  ReseedRng();

  if (gRepeatedKeys & DPAD_DOWN) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    if (screen->menuCursor >= NUM_LANGUAGES - 1) screen->menuCursor = 0;
    else screen->menuCursor++;
    LanguageScreenHandleLanguageChanged();
  } else if (gRepeatedKeys & DPAD_UP) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    if (screen->menuCursor < 1) screen->menuCursor = NUM_LANGUAGES - 1;
    else screen->menuCursor--;
    LanguageScreenHandleLanguageChanged();
  }

  LanguageScreenRenderUI();

  if (gRepeatedKeys & (DPAD_DOWN | DPAD_UP)) return;

  if (screen->creatingNewProfile) {
    if (gPressedKeys & (A_BUTTON | START_BUTTON)) {
      m4aSongNumStart(SE_SELECT);
      gLoadedSaveGame->language = screen->menuCursor + 1;
      LanguageScreenHandleExit();
    }
    return;
  }

  if (gPressedKeys & A_BUTTON) {
    m4aSongNumStart(SE_SELECT);
    screen->optionsScreen->language = screen->menuCursor;
    LanguageScreenHandleExit();
  }

  if (gPressedKeys & B_BUTTON) {
    m4aSongNumStart(SE_RETURN);
    LanguageScreenHandleExit();
  }
}

/** LanguageScreenHandleLanguageChanged, 0x08066C2C: the title and the buttons' words in the language now chosen, its
 *  name lit, and the frame moved to it. */
void LanguageScreenHandleLanguageChanged(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  struct Sprite *headerFooter = screen->headerFooter;
  struct Sprite *option = screen->languageOptions;
  struct Sprite *outline = &screen->optionOutline;
  const struct ScreenText *title = &sLanguageScreenTitles[screen->menuCursor];
  const struct ScreenText *controls;
  s16 i;

  if (screen->creatingNewProfile != TRUE) controls = &sLanguageScreenEditControlsText[screen->menuCursor];
  else controls = &sLanguageScreenNewControlsText[screen->menuCursor];

  outline->y = screen->menuCursor * 15 + 40;

  for (i = 0; i < NUM_LANGUAGES; i++, option++) option->palId = (screen->menuCursor ^ i) ? 1 : 0;

  headerFooter->variant = title->variant;
  headerFooter->graphics.anim = title->anim;
  UpdateSpriteAnimation(headerFooter);

  headerFooter++;
  headerFooter->variant = controls->variant;
  headerFooter->graphics.anim = controls->anim;
  UpdateSpriteAnimation(headerFooter);
}

/** LanguageScreenCreateBackgroundsUI, 0x0806B0AC: the screen's background picture. */
void LanguageScreenCreateBackgroundsUI(struct LanguageScreen *screen) {
  TIME(0x0806B0AC, 0x0806B0CE, 0x0806B855);
  OptionsInitBackground(&screen->background, 0, 7, TM_OPTIONS_LANGUAGE_SELECT, 30, 20, 0, 0, 0, 0);
  TIME(0x0806B0D0, 0x0806B0D4, BACK);
}

/** Task_LanguageScreenFadeIn, 0x0806B0D8: the screen as it fades in, which takes no button until it's done. */
void Task_LanguageScreenFadeIn(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  struct ScreenFade *fade = &screen->fade;

  LanguageScreenRenderUI();
  ReseedRng();

  if (UpdateScreenFade(fade)) gCurTask->main = CODE(Task_LanguageScreenMain);
}

/** LanguageScreenHandleExit, 0x0806B110: the start of the screen's fade out. */
void LanguageScreenHandleExit(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  struct ScreenFade *fade = &screen->fade;

  fade->window = SCREEN_FADE_USE_WINDOW_0;
  fade->flags = SCREEN_FADE_FLAG_LIGHTEN;
  fade->brightness = 0;
  fade->speed = 0x100;
  fade->bldAlpha = 0;
  fade->bldCnt = BLEND_ALL_DARKEN;

  UpdateScreenFade(fade);
  gCurTask->main = CODE(Task_LanguageScreenFadeOutAndExit);
}

/** Task_LanguageScreenFadeOutAndExit, 0x0806B14C: the screen as it fades out, then the name's at a first start, or the
 *  options again. */
void Task_LanguageScreenFadeOutAndExit(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  struct ScreenFade *fade = &screen->fade;
  ReseedRng();

  if (!UpdateScreenFade(fade)) {
    LanguageScreenRenderUI();
    return;
  }

  if (screen->creatingNewProfile == TRUE) CreateNewProfileNameScreen(NEW_PROFILE_NAME_START_GAME);
  else screen->optionsScreen->state = OPTIONS_SCREEN_STATE_ACTIVE;

  TaskDestroy(gCurTask);
}

/** ReseedRng, 0x0806B1B8: the random numbers started again from the last ones, so how long the player takes matters. */
void ReseedRng(void) {
  SHUFFLE_RNG_SEED(0x0806B1B8, 0x0806B1BA);
  TIME(0x0806B1F2, 0x0806B1F6, BACK);
}

/** LanguageScreenRenderUI, 0x0806B1F8: the title, the buttons' words, the languages' names and the frame, drawn. */
void LanguageScreenRenderUI(void) {
  struct LanguageScreen *screen = TASK_DATA(gCurTask);
  struct Sprite *headerFooter = screen->headerFooter;
  struct Sprite *option = screen->languageOptions;
  struct Sprite *outline = &screen->optionOutline;
  s16 i;

  for (i = 0; i < 2; i++, headerFooter++) DisplaySprite(headerFooter);
  for (i = 0; i < NUM_LANGUAGES; i++, option++) DisplaySprite(option);
  DisplaySprite(outline);
}

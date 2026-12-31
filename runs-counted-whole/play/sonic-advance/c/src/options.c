// The Options menu, from the main menu: the player's data, the difficulty, the time limit, the sound test, the language,
// which button jumps, and deleting the save. What it changes is written to the cartridge as it's left.
#include "core.h"
#include "dma.h"
#include "malloc.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "ui.h"
#ifndef MATCHING
#include "stack.h"
#endif

void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
void m4aSoundVSyncOn(void);
void CreateMainMenu(u32 param0);
void CreatePlayerDataMenu(void);
void CreateSoundTest(void);
u32 EraseSaves(void);

#define MUS_CHARACTER_SELECTION 3
#define MUS_OPTIONS 11
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define A_BUTTON 0x0001
#define B_BUTTON 0x0002
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 160
#define DISPLAY_CENTER_X 120
#define DISPLAY_CENTER_Y 80
#define DISPCNT_WIN0_ON 0x2000
#define DISPCNT_WIN1_ON 0x4000
#define DISPCNT_OBJWIN_ON 0x8000
#define NUM_LANGUAGES 2
// the menu's lines, in their order: the player's data, the difficulty, the time limit, the sound test, the language,
// the buttons, deleting the save, and the end
#define NUM_OPTIONS 8

// where the save keeps the time limit being off, and the buttons swapped
#define SAVE_TIME_LIMIT_OFF (gLoadedSaveGame.language)
#define SAVE_BUTTONS_SWAPPED (gLoadedSaveGame.timeLimitDisabled)

/** The menu's task: the cursor, its lines, what the difficulty, the time limit, the language and the buttons are set
 *  to, the question of deleting the save, the bar, the title and a sprite nothing shows, its fade, how far the title
 *  has gone, the line chosen, and whether it's picked, or which answer is chosen. */
struct OptionsMenu {
  /* 0x000 */ struct Sprite s0;
  /* 0x030 */ struct Sprite sprites30[NUM_OPTIONS];
  /* 0x1B0 */ struct Sprite s1B0;
  /* 0x1E0 */ struct Sprite s1E0;
  /* 0x210 */ struct Sprite s210;
  /* 0x240 */ struct Sprite s240;
  /* 0x270 */ struct Sprite s270;
  /* 0x2A0 */ struct Sprite s2A0;
  /* 0x2D0 */ struct Sprite s2D0;
  /* 0x300 */ struct Sprite s300;
  /* 0x330 */ struct StrcUi_805423C unk330;
  /* 0x33C */ u16 unk33C;
  /* 0x33E */ u8 unk33E;
  /* 0x33F */ u8 unk33F;
  /* 0x340 */ u8 unk340;
  /* 0x341 */ u8 filler341[3];
};

/** The lines' animation in each language, each line's picture, the title's animation in each language, the pictures of
 *  each difficulty, of the time limit on and off and of each button, how many tiles each line takes, the question's
 *  picture in each language, first asked and asked again, and the window over each answer in each language. */
extern const u16 gUnknown_080B8374[NUM_LANGUAGES];
extern const u8 gUnknown_080B8378[NUM_OPTIONS];
extern const u16 gUnknown_080B8380[NUM_LANGUAGES];
extern const u8 gUnknown_080B8384[2];
extern const u8 gUnknown_080B8386[2];
extern const u8 gUnknown_080B8388[2];
extern const u8 gUnknown_080B838A[NUM_OPTIONS];
extern const u8 gUnknown_080B8392[NUM_LANGUAGES * 2];
extern const u16 gUnknown_080B8396[NUM_LANGUAGES * 2][2];
/** What each line opens. */
extern void (*const sOptionsSelectFuncs[NUM_OPTIONS])(void);
/** The background's colours, tiles and layout. */
extern const u16 gUnknown_086C5650[16];
extern const u8 gUnknown_086C5670[0xA0];
extern const u8 gUnknown_086C5710[0x500];

void Task_OptionsMenuMain(void);
void DrawOptionsMenu(void);
void Task_OptionsDeleteAsk(void);
void Task_OptionsDeleteAskAgain(void);
void Task_OptionsFadeOut(void);
void TaskDestructor_OptionsMenu(struct Task *t);
void OptionsSelectEnd(void);

/** CreateOptionsMenu, 0x080105EC: the menu's screen and task: the cursor, its eight lines in the save's language, what
 *  four of them are set to, the question of deleting everything, the bar and the title, its background, the first step
 *  of its fade and its song. */
void CreateOptionsMenu(void) {
  struct Strc_80528AC sp4;
  struct Sprite *s;
  struct StrcUi_805423C *temp_r0_4;
  u8 i;

  struct OptionsMenu *menu;

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1E03;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  TIME(0x080105EC, 0x08010614, 0x080535C9, IW, IW, IW, IW);
  sub_80535FC();
  TIME(0x08010616, 0x08010618, 0x08053641);
  UiGfxStackInit();
  gDispCnt &= 0x1FFF;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;

  TIME(0x0801061A, 0x0801063A, 0x08001589, IW, IW, IW, IW);
  menu = TASK_DATA(TaskCreate(CODE(Task_OptionsMenuMain), sizeof(struct OptionsMenu), 0x2000U, 0U, CODE(TaskDestructor_OptionsMenu)));
  menu->unk33F = 0;
  menu->unk33C = 0;
  menu->unk33E = 0;
  menu->unk340 = 1;

  s = &menu->s0;
  s->x = 0;
  s->y = 0;
  TIME(0x0801063C, 0x08010666, 0x08006B55, IW, IW, IW, IW, IW, IW, IW);
  s->graphics.dest = VramMalloc(0x16U);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = 0x359;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08010668, 0x0801069C, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_OPTIONS; i++) {
    s = &menu->sprites30[i];
    s->x = 25;
    s->y = 38 + (i * 0x10);
    TIME(i == 0 ? 0x0801069E : 0x080106BA, 0x080106D6, 0x08006B55, IW, IW, ROM);
    s->graphics.dest = VramMalloc(gUnknown_080B838A[i]);
    s->oamFlags = SPRITE_OAM_ORDER(15);
    s->graphics.size = 0;
    s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
    s->variant = gUnknown_080B8378[i];
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    TIME(0x080106D8, 0x08010728, 0x080034CD, IW, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0801072A, 0x08010732, i < NUM_OPTIONS - 1 ? 0x080106BB : 0x08010735);
  }

  s = &menu->s1B0;
  s->x = 220;
  s->y = 54;
  TIME(0x08010734, 0x0801074A, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(0x10U);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8384[gLoadedSaveGame.difficultyLevel];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant |= ~0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801074C, 0x0801079A, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s1E0;
  s->x = 0xDC;
  s->y = 0x46;
  TIME(0x0801079C, 0x080107AE, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(8U);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8386[SAVE_TIME_LIMIT_OFF];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant |= ~0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080107B0, 0x080107FA, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s210;
  s->x = 220;
  s->y = 102;
  TIME(0x080107FC, 0x0801080E, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(0x10U);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = 10;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08010810, 0x08010854, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s240;
  s->x = 0xDC;
  s->y = 0x76;
  TIME(0x08010856, 0x08010868, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(0x10U);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8388[SAVE_BUTTONS_SWAPPED];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801086A, 0x080108B4, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s270;
  s->x = DISPLAY_CENTER_X;
  s->y = DISPLAY_CENTER_Y;
  TIME(0x080108B6, 0x080108C8, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(0x90U);
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = 877;
  s->variant = gUnknown_080B8392[gLoadedSaveGame.uiLanguage];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080108CA, 0x0801090A, 0x080034CD, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s2A0;
  s->x = 0;
  s->y = 7;
  TIME(0x0801090C, 0x0801091C, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(12);
  s->oamFlags = 0x40;
  s->graphics.size = 0;
  s->graphics.anim = 867;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801091E, 0x08010956, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s2D0;
  s->x = 0;
  s->y = 17;
  TIME(0x08010958, 0x08010968, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(0x16U);
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8380[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801096A, 0x080109AA, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &menu->s300;
  s->x = DISPLAY_WIDTH - 1;
  s->y = DISPLAY_HEIGHT - 1;
  TIME(0x080109AC, 0x080109BE, 0x08006B55, IW, IW);
  s->graphics.dest = VramMalloc(1U);
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = 0x35F;
  s->variant = 0xF;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x80000;
  TIME(0x080109C0, 0x080109DC, 0x08010A85, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x08010A84, 0x08010AA2, 0x080034CD, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  sp4.uiGfxID = 128;
  sp4.unk2B = 1;
  sp4.tiles = &gUnknown_086C5670[0];
  sp4.tilesSize = sizeof(gUnknown_086C5670);
  sp4.palette = &gUnknown_086C5650[0];
  sp4.paletteSize = sizeof(gUnknown_086C5650);
  sp4.layout = &gUnknown_086C5710[0];
  sp4.layoutSize = sizeof(gUnknown_086C5710);
  sp4.unk28 = 0;
  sp4.unk29 = 0;
  sp4.unk2A = 0x15;
#ifndef MATCHING
  {
    // the original never sets where the background's picture is, so what earlier calls left on the stack there goes on,
    // in its frame 8 bytes above its eight pushes and its 0x48 bytes of locals (kit/gba/c/stack.h)
    u32 at = (u32)gba_stack_asm_sp(-0x68 + 8);
    u32 leftover = (u32)gba_stack_peek(at + 4, 4);

    sp4.unk0.unk4 = (u32)gba_stack_peek(at, 4);
    sp4.unk0.unk8 = leftover;
    sp4.unk0.unk9 = leftover >> 8;
    sp4.unk0.unkA = leftover >> 16;
    sp4.unk0.unkB = leftover >> 24;
  }
#endif
  TIME(0x08010AA4, 0x08010ADC, 0x08052879, IW, IW, IW, IW, IW);
  sub_80528AC(&sp4);

  temp_r0_4 = &menu->unk330;
  temp_r0_4->unk0 = 0;
  temp_r0_4->unk2 = 1;
  temp_r0_4->unk4 = 2;
  temp_r0_4->unk6 = 0;
  temp_r0_4->unk8 = 0x100;
  temp_r0_4->unkA = 0x10;
  TIME(0x08010ADE, 0x08010AF8, 0x08054209, IW, IW, IW, IW, IW, IW);
  sub_805423C(temp_r0_4);

  TIME(0x08010AFA, 0x08010AFE, 0x080977E5);
  m4aSongNumStart(MUS_OPTIONS);
  TIME(0x08010B00, 0x08010B0E, BACK);
}

/** Task_OptionsMenuMain, 0x08010B20: up and down choose a line once it's faded in, and A picks it: the ones that leave the
 *  menu fade it out first, and the rest open at once. B leaves for the main menu. */
void Task_OptionsMenuMain(void) {
  struct StrcUi_805423C *strc;

  struct OptionsMenu *menu = TASK_DATA(gCurTask);

  strc = &menu->unk330;
  menu->unk33F = 0;
  gBgScrollRegs[0][0] = 0;
  TIME(0x08010B20, 0x08010B42, 0x08054209, IW, IW, IW, IW);
  if (sub_805423C(strc) != 0) {
    TIME(0x08010B44, 0x08010B48, 0x08010B4D);
    TIME(0x08010B4C, 0x08010B52, (s16)strc->unk4 == 2 ? 0x08010B55 : 0x08010C21, IW);
#ifndef MATCHING
    if ((s16)strc->unk4 != 2) {
      TIME(0x08010C20, 0x08010C28, menu->unk33E == 0 ? 0x08010C33 : 0x08010C2B, IW);
      if (menu->unk33E != 0) {
        TIME(0x08010C2A, 0x08010C2C, menu->unk33E == 3 ? 0x08010C33 : 0x08010C2F);
        if (menu->unk33E != 3) TIME(0x08010C2E, 0x08010C30, menu->unk33E == 4 ? 0x08010C33 : 0x08010C5D);
      }
    }
#endif
    if ((s16)strc->unk4 == 2) {
      TIME(0x08010B54, 0x08010B5E, (DPAD_UP & gRepeatedKeys) ? 0x08010B61 : 0x08010B95, IW);
      if (DPAD_UP & gRepeatedKeys) {
        TIME(0x08010B60, 0x08010B64, 0x080977E5);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);

        TIME(0x08010B66, 0x08010B76, menu->unk33E == 0 ? 0x08010B79 : 0x08010BB9, IW, IW);
        if (--menu->unk33E > 7U) {
          menu->unk33E = 7;
          TIME(0x08010B78, 0x08010B7A, 0x08010BB7);
          TIME(0x08010BB6, 0x08010BB6, 0x08010BB9, IW);
        }
      } else if (DPAD_DOWN & gRepeatedKeys) {
        TIME(0x08010B94, 0x08010B9A, 0x08010B9D);
        TIME(0x08010B9C, 0x08010BA0, 0x080977E5);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);

        TIME(0x08010BA2, 0x08010BB2, menu->unk33E == 7 ? 0x08010BB5 : 0x08010BB9, IW, IW);
        if (++menu->unk33E > 7) {
          menu->unk33E = 0;
          TIME(0x08010BB4, 0x08010BB6, 0x08010BB9, IW);
        }
      }
#ifndef MATCHING
      else TIME(0x08010B94, 0x08010B9A, 0x08010BB9);
#endif

      TIME(0x08010BB8, 0x08010BC2, (A_BUTTON & gPressedKeys) ? 0x08010BC5 : 0x08010C0D, IW);
      if (A_BUTTON & gPressedKeys) {
        TIME(0x08010BC4, 0x08010BC8, 0x080977E5);
        m4aSongNumStart(SE_SELECT);

#ifndef MATCHING
        TIME(0x08010BCA, 0x08010BD2, menu->unk33E == 0 ? 0x08010BDD : 0x08010BD5, IW);
        if (menu->unk33E != 0) {
          TIME(0x08010BD4, 0x08010BD6, menu->unk33E == 3 ? 0x08010BDD : 0x08010BD9);
          if (menu->unk33E != 3) TIME(0x08010BD8, 0x08010BDA, menu->unk33E == 4 ? 0x08010BDD : 0x08010BF5);
        }
#endif
        if ((menu->unk33E == 0) || (menu->unk33E == 3) || (menu->unk33E == 4)) {
          strc->unk4 = 1;
          strc->unk6 = 0;
          TIME(0x08010BDC, 0x08010BE4, 0x08010C5D, IW, IW);
        } else {
          menu->unk33F = 1;
          TIME(0x08010BF4, 0x08010C00, 0x08010C43, IW, IW);
          TIME(0x08010C42, 0x08010C4A, 0x08099845, ROM);
          TIME(0x08099844, 0x08099844, (u32)sOptionsSelectFuncs[menu->unk33E]);
          CALL(sOptionsSelectFuncs[menu->unk33E])();
          TIME(0x08010C4C, 0x08010C4C, 0x08010C61);
          TIME(0x08010C60, 0x08010C64, BACK);
          return;
        }
      } else if (B_BUTTON & gPressedKeys) {
        TIME(0x08010C0C, 0x08010C12, 0x08010C15);
        TIME(0x08010C14, 0x08010C18, 0x080977E5);
        m4aSongNumStart(SE_RETURN);
        TIME(0x08010C1A, 0x08010C1C, 0x080116ED);
        OptionsSelectEnd();
        TIME(0x08010C1E, 0x08010C1E, 0x08010C61);
        TIME(0x08010C60, 0x08010C64, BACK);
        return;
      }
#ifndef MATCHING
      else TIME(0x08010C0C, 0x08010C12, 0x08010C5D);
#endif
    } else if ((menu->unk33E == 0) || (menu->unk33E == 3) || (menu->unk33E == 4)) {
      menu->unk33F = 1;
      TIME(0x08010C32, 0x08010C4A, 0x08099845, IW, IW, ROM);
      TIME(0x08099844, 0x08099844, (u32)sOptionsSelectFuncs[menu->unk33E]);
      CALL(sOptionsSelectFuncs[menu->unk33E])();
      TIME(0x08010C4C, 0x08010C4C, 0x08010C61);
      TIME(0x08010C60, 0x08010C64, BACK);
      return;
    }
  }
#ifndef MATCHING
  else {
    TIME(0x08010B44, 0x08010B48, 0x08010B4B);
    TIME(0x08010B4A, 0x08010B4A, 0x08010C5D);
  }
#endif

  TIME(0x08010C5C, 0x08010C5E, 0x08010C69);
  DrawOptionsMenu();
  TIME(0x08010C60, 0x08010C64, BACK);
}

/** DrawOptionsMenu, 0x08010C68: the menu drawn: the cursor beside the line chosen, the lines, the chosen one a little to the right
 *  and in its other colours once picked, what the save has them set to, the bar, and the title going by. */
void DrawOptionsMenu(void) {
  u8 i;

  struct OptionsMenu *menu = TASK_DATA(gCurTask);
  struct Sprite *s = &menu->s0;

  s->x = 9;
  s->y = (menu->unk33E * 16) + 28;
  TIME(0x08010C68, 0x08010C90, 0x08004159, IW, IW, IW, IW, IW);
  DisplaySprite(s);

  for (i = 0; i < 8; i++) {
    s = &menu->sprites30[i];
    TIME(i == 0 ? 0x08010C92 : 0x08010C94, 0x08010CA6, menu->unk33E == i ? 0x08010CA9 : 0x08010CD7, IW);
    if (menu->unk33E == i) {
      TIME(0x08010CA8, 0x08010CB0, menu->unk33F != 0 ? 0x08010CB3 : 0x08010CCD, IW);
      if (menu->unk33F != 0) {
        s->palId = 1;
        TIME(0x08010CB2, 0x08010CBA, 0x08010CD3, IW);
        TIME(0x08010CD2, 0x08010CD4, 0x08010CD9);
      } else {
        s->palId = 0;
        TIME(0x08010CCC, 0x08010CD4, 0x08010CD9, IW);
      }
      s->x = 30;
      s->y = (i * 16) + 38;
    } else {
      s->x = 25;
      s->y = (i * 16) + 38;
    }
    TIME(menu->unk33E == i ? 0x08010CD8 : 0x08010CD6, 0x08010CE4, 0x08004159, IW, IW);
    DisplaySprite(s);
    TIME(0x08010CE6, 0x08010CEE, i < 7 ? 0x08010C95 : 0x08010CF1);
  }

  s = &menu->s1B0;
  s->x = 220;
  s->y = 54;
  s->prevVariant = -1;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8384[gLoadedSaveGame.difficultyLevel];
  TIME(0x08010CF0, 0x08010D28, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08010D2A, 0x08010D2E, 0x08004159);
  DisplaySprite(s);

  s = &menu->s1E0;
  s->x = 220;
  s->y = 70;
  s->prevVariant = -1;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8386[SAVE_TIME_LIMIT_OFF];
  TIME(0x08010D30, 0x08010D60, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08010D62, 0x08010D66, 0x08004159);
  DisplaySprite(s);

  s = &menu->s210;
  s->x = 220;
  s->y = 102;
  TIME(0x08010D68, 0x08010D78, 0x08004159, IW, IW);
  DisplaySprite(s);

  s = &menu->s240;
  s->x = 220;
  s->y = 118;
  s->prevVariant = -1;
  s->graphics.anim = gUnknown_080B8374[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8388[SAVE_BUTTONS_SWAPPED];
  TIME(0x08010D7A, 0x08010DAA, 0x080034CD, IW, IW, IW, IW, ROM, IW, IW, ROM, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08010DAC, 0x08010DB0, 0x08004159);
  DisplaySprite(s);

  s = &menu->s2A0;

  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    s->y = 15;
    TIME(i == 0 ? 0x08010DB2 : 0x08010DBC, 0x08010DC6, 0x08004159, IW, IW);
    DisplaySprite(s);
    TIME(0x08010DC8, 0x08010DD0, i < 7 ? 0x08010DBD : 0x08010DD3);
  }

  s = &menu->s2D0;
  TIME(0x08010DD2, 0x08010DEA, menu->unk33C >= 99 ? 0x08010DED : 0x08010DF3, IW, IW);
  if (++menu->unk33C >= 100) {
    menu->unk33C -= 100;
    TIME(0x08010DEC, 0x08010DF0, 0x08010DF3, IW);
  }

  for (i = 0; i < 4; i++) {
    s->x = (100 * i) - menu->unk33C;
    s->y = 17;
    TIME(i == 0 ? 0x08010DF2 : 0x08010DF4, 0x08010E0E, 0x08004159, i, IW, IW, IW);
    DisplaySprite(s);
    TIME(0x08010E10, 0x08010E18, i < 3 ? 0x08010DF5 : 0x08010E1B);
  }
  TIME(0x08010E1A, 0x08010E22, BACK);
}

/** Task_OptionsDifficulty, 0x08010E44: left and right set the difficulty, Easy or Normal, until A or B. */
void Task_OptionsDifficulty(void) {
  if (gRepeatedKeys & DPAD_LEFT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    gLoadedSaveGame.difficultyLevel = 1;
  } else if (gRepeatedKeys & DPAD_RIGHT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    gLoadedSaveGame.difficultyLevel = 0;
  }

  DrawOptionsMenu();

  if (gPressedKeys & (A_BUTTON | B_BUTTON)) {
    m4aSongNumStart(SE_SELECT);
    gCurTask->main = CODE(Task_OptionsMenuMain);
  }
}

/** Task_OptionsTimeUp, 0x08010EB4: left and right turn the time limit off or on, until A or B. */
void Task_OptionsTimeUp(void) {
  if (gRepeatedKeys & DPAD_LEFT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    SAVE_TIME_LIMIT_OFF = 1;
  } else if (gRepeatedKeys & DPAD_RIGHT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    SAVE_TIME_LIMIT_OFF = 0;
  }

  DrawOptionsMenu();

  if (gPressedKeys & (A_BUTTON | B_BUTTON)) {
    m4aSongNumStart(SE_SELECT);
    gCurTask->main = CODE(Task_OptionsMenuMain);
  }
}

/** Task_OptionsButtonConfig, 0x08010F24: left and right set which button jumps, until A or B. */
void Task_OptionsButtonConfig(void) {
  if (gRepeatedKeys & DPAD_LEFT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    SAVE_BUTTONS_SWAPPED = 0;
  } else if (gRepeatedKeys & DPAD_RIGHT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    SAVE_BUTTONS_SWAPPED = 1;
  }

  DrawOptionsMenu();

  if (gPressedKeys & (A_BUTTON | B_BUTTON)) {
    m4aSongNumStart(SE_SELECT);
    gCurTask->main = CODE(Task_OptionsMenuMain);
  }
}

/** OptionsSelectDeleteGameData, 0x08011000: everything darkens but the question of deleting the save, with NO chosen. */
void OptionsSelectDeleteGameData(void) {
  struct OptionsMenu *menu = TASK_DATA(gCurTask);
  struct Sprite *s = &menu->s270;

  menu->unk33F = 2;
  s->variant = gUnknown_080B8392[gLoadedSaveGame.uiLanguage];
  s->prevVariant = -1;
  UpdateSpriteAnimation(s);
  DrawOptionsMenu();
  gDispCnt |= 0x4000;

  gBldRegs.bldCnt = 0x3FBF;
  gBldRegs.bldAlpha = 0x10;
  gBldRegs.bldY = 12;
  gWinRegs[1] = gUnknown_080B8396[gLoadedSaveGame.uiLanguage * 2 + 1][0];
  gWinRegs[3] = gUnknown_080B8396[gLoadedSaveGame.uiLanguage * 2 + 1][1];
  gWinRegs[4] = 0x3F00;
  gWinRegs[5] = 0x1F;

  gCurTask->main = CODE(Task_OptionsDeleteAsk);
}

/** Task_OptionsDeleteAsk, 0x080110B8: left and right choose YES or NO, the window over the one chosen. NO or B goes back to
 *  the menu, and YES asks again. */
void Task_OptionsDeleteAsk(void) {
  struct Sprite *s;

  struct OptionsMenu *menu = TASK_DATA(gCurTask);

  s = &menu->s270;
  if (DPAD_LEFT & gRepeatedKeys) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    menu->unk33F = 1;
  } else if (DPAD_RIGHT & gRepeatedKeys) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    menu->unk33F = 2;
  }

  gWinRegs[1] = gUnknown_080B8396[(menu->unk33F - 1) + (gLoadedSaveGame.uiLanguage * 2)][0];
  gWinRegs[3] = gUnknown_080B8396[(menu->unk33F - 1) + (gLoadedSaveGame.uiLanguage * 2)][1];

  if (!(B_BUTTON & gPressedKeys)) {
    if (A_BUTTON & gPressedKeys) {
      if (menu->unk33F != 1) {
      lbl:
        gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON);
        gBldRegs.bldCnt = 0;
        gBldRegs.bldY = 0;
        menu->unk33F = 0;
        m4aSongNumStart(SE_RETURN);
        gCurTask->main = CODE(Task_OptionsMenuMain);
      } else {
        s->variant = gUnknown_080B8392[gLoadedSaveGame.uiLanguage + 2];
        s->prevVariant = -1;
        UpdateSpriteAnimation(s);
        menu->unk33F = 2;
        m4aSongNumStart(SE_SELECT);
        gCurTask->main = CODE(Task_OptionsDeleteAskAgain);
      }
    }
  } else {
    goto lbl;
  }

  DisplaySprite(s);
  DrawOptionsMenu();
}

/** Task_OptionsDeleteAskAgain, 0x080111F0: asked again. NO or B goes back to the first question. YES empties the cartridge's
 *  save and the game's own, all but the language, with interrupts and sound off meanwhile. */
void Task_OptionsDeleteAskAgain(void) {
  struct Sprite *s;

  struct OptionsMenu *menu = TASK_DATA(gCurTask);

  s = &menu->s270;
  // (for the console's time: the way that empties the save, whose flash counts its waits by the console's clock)
  TIME(0x080111F0, 0x08011218, (DPAD_LEFT & gRepeatedKeys) ? 0x0801121B : 0x08011239, IW, IW, IW);
#ifndef MATCHING
  if (DPAD_LEFT & gRepeatedKeys) TIME(0x0801121A, 0x0801121E, 0x080977E5);
  else {
    TIME(0x08011238, 0x0801123E, (DPAD_RIGHT & gRepeatedKeys) ? 0x08011241 : 0x0801124F);
    if (DPAD_RIGHT & gRepeatedKeys) TIME(0x08011240, 0x08011244, 0x080977E5);
  }
#endif
  if (DPAD_LEFT & gRepeatedKeys) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    menu->unk33F = 1;
    TIME(0x08011220, 0x08011226, 0x0801124D);
    TIME(0x0801124C, 0x0801124C, 0x0801124F, IW);
  } else if (DPAD_RIGHT & gRepeatedKeys) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    menu->unk33F = 2;
    TIME(0x08011246, 0x0801124C, 0x0801124F, IW);
  }

  gWinRegs[1] = gUnknown_080B8396[(menu->unk33F - 1) + (gLoadedSaveGame.uiLanguage * 2)][0];
  gWinRegs[3] = gUnknown_080B8396[(menu->unk33F - 1) + (gLoadedSaveGame.uiLanguage * 2)][1];

  TIME(0x0801124E, 0x08011290, (B_BUTTON & gPressedKeys) ? 0x080112A5 : 0x08011293, IW, IW, ROM, IW, IW, IW, ROM, IW, IW);
#ifndef MATCHING
  if (!(B_BUTTON & gPressedKeys)) {
    TIME(0x08011292, 0x08011298, (A_BUTTON & gPressedKeys) ? 0x0801129D : 0x0801129B);
    if (A_BUTTON & gPressedKeys) TIME(0x0801129C, 0x080112A2, menu->unk33F == 1 ? 0x080112FD : 0x080112A5, IW);
    else TIME(0x0801129A, 0x0801129A, 0x080113FF);
  }
#endif
  if (B_BUTTON & gPressedKeys) {
    goto lbl;
  } else {
    if (A_BUTTON & gPressedKeys) {
      if (menu->unk33F != 1) {
      lbl:
        menu->unk33F = 2;
        s->variant = gUnknown_080B8392[gLoadedSaveGame.uiLanguage];
        s->prevVariant = -1;
        UpdateSpriteAnimation(s);
        m4aSongNumStart(SE_RETURN);
        gCurTask->main = CODE(Task_OptionsDeleteAsk);
      } else {
        u16 prevIME, prevIE, prevDispstat;
        s32 uiLanguage = gLoadedSaveGame.uiLanguage;

        TIME(0x080112FC, 0x08011304, 0x08097919, IW);
        m4aMPlayAllStop();
        TIME(0x08011306, 0x08011308, 0x08097DE9);
        m4aSoundVSyncOff();

        gFlags |= FLAGS_8000;

        prevIE = REG_READ16(REG_IE);
        prevIME = REG_READ16(REG_IME);
        TIME(0x0801130A, 0x08011322, 0x08011325, IW, 0x04000200, 0x04000208);
        prevDispstat = REG_READ16(REG_DISPSTAT);

        REG_WRITE16(REG_IE, 0);
        REG_READ16(REG_IE);
        REG_WRITE16(REG_IME, 0);
        REG_READ16(REG_IME);
        REG_WRITE16(REG_DISPSTAT, 0);
        REG_READ16(REG_DISPSTAT);

        gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;

        DMA_SLOW_STOP(0);
        DMA_SLOW_STOP(1);
        DMA_SLOW_STOP(2);
        DMA_SLOW_STOP(3);

        TIME(0x08011324, 0x080113A0, 0x08012F21, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208,
             0x04000004, 0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
             0x040000BA, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6,
             0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE,
             0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
        EraseSaves();
        REG_WRITE16(REG_IE, prevIE);
        REG_READ16(REG_IE);
        REG_WRITE16(REG_IME, prevIME);
        REG_READ16(REG_IME);
        REG_WRITE16(REG_DISPSTAT, prevDispstat);
        REG_READ16(REG_DISPSTAT);

        TIME(0x080113A2, 0x080113BC, 0x08097E65, IW, 0x04000200, 0x04000200, IW, 0x04000208, 0x04000208, 0x04000004,
             0x04000004);
        m4aSoundVSyncOn();
        gFlags &= 0xFFFF7FFF;
        TIME(0x080113BE, 0x080113CC, 0x080977E5, IW, IW);
        m4aSongNumStart(SE_SELECT);
        TIME(0x080113CE, 0x080113D0, 0x0803CD05);
        CreateEmptySaveGame();
        gLoadedSaveGame.uiLanguage = uiLanguage;
        gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON);
        gBldRegs.bldCnt = 0;
        gBldRegs.bldY = 0;
        menu->unk33F = 0;
        TIME(0x080113D2, 0x080113F4, 0x080977E5, IW, IW, IW, IW, IW, IW, IW);
        m4aSongNumStart(MUS_OPTIONS);
        TIME(0x080113F6, 0x080113FC, 0x080113FF, IW, IW);
        gCurTask->main = CODE(Task_OptionsMenuMain);
      }
    }
  }

  TIME(0x080113FE, 0x08011402, 0x08004159);
  DisplaySprite(s);
  TIME(0x08011404, 0x08011406, 0x08010C69);
  DrawOptionsMenu();
  TIME(0x08011408, 0x08011416, BACK);
}

/** Task_OptionsLeave, 0x08011454: the save written, with interrupts and sound off meanwhile, and the main menu. */
void Task_OptionsLeave(void) {
  // each held as a word, as the compiler holds them, which its debugging records then place
  u32 prevIME, prevIE, prevDispstat;
  TIME(0x08011454, 0x08011464, 0x08001621, IW);
  TaskDestroy(gCurTask);
  TIME(0x08011466, 0x08011468, 0x08097919);
  m4aMPlayAllStop();
  TIME(0x0801146A, 0x0801146C, 0x08097DE9);
  m4aSoundVSyncOff();

  gFlags |= FLAGS_8000;

  prevIE = REG_READ16(REG_IE);
  prevIME = REG_READ16(REG_IME);
  TIME(0x0801146E, 0x08011486, 0x08011489, IW, 0x04000200, 0x04000208);
  prevDispstat = REG_READ16(REG_DISPSTAT);

  REG_WRITE16(REG_IE, 0);
  REG_READ16(REG_IE);
  REG_WRITE16(REG_IME, 0);
  REG_READ16(REG_IME);
  REG_WRITE16(REG_DISPSTAT, 0);
  REG_READ16(REG_DISPSTAT);

  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;

  DMA_SLOW_STOP(0);
  DMA_SLOW_STOP(1);
  DMA_SLOW_STOP(2);
  DMA_SLOW_STOP(3);

  TIME(0x08011488, 0x08011506, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004,
       0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000C6,
       0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2, 0x040000D2, 0x040000D2,
       0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE,
       0x040000DE, 0x040000DE);
  WriteSaveGame();

  REG_WRITE16(REG_IE, prevIE);
  REG_READ16(REG_IE);
  REG_WRITE16(REG_IME, prevIME);
  REG_READ16(REG_IME);
  REG_WRITE16(REG_DISPSTAT, prevDispstat);
  REG_READ16(REG_DISPSTAT);

  TIME(0x08011508, 0x0801151C, 0x08097E65, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);
  m4aSoundVSyncOn();
  gFlags &= 0xFFFF7FFF;
  gDispCnt &= 0x1FFF;
  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldY = 0;
  TIME(0x0801151E, 0x08011542, 0x0800D8FD, IW, IW, IW, IW, IW, IW);
  CreateMainMenu(1);
  TIME(0x08011544, 0x08011550, BACK);
}

/** TaskDestructor_OptionsMenu, 0x08011588: the menu gone, its sprites' tiles given back. */
void TaskDestructor_OptionsMenu(struct Task *t) {
  u8 i;

  struct OptionsMenu *menu = TASK_DATA(t);

  TIME(0x08011588, 0x08011596, 0x08006C35, IW, IW);
  VramFree(menu->s0.graphics.dest);
  TIME(0x08011598, 0x0801159C, 0x0801159F);
  for (i = 0; i < 8; i++) {
    TIME(0x0801159E, 0x080115AA, 0x08006C35, IW);
    VramFree(menu->sprites30[i].graphics.dest);
    TIME(0x080115AC, 0x080115B4, i < 7 ? 0x0801159F : 0x080115B7);
  }

  TIME(0x080115B6, 0x080115C0, 0x08006C35, IW);
  VramFree(menu->s1B0.graphics.dest);
  TIME(0x080115C2, 0x080115CC, 0x08006C35, IW);
  VramFree(menu->s1E0.graphics.dest);
  TIME(0x080115CE, 0x080115D8, 0x08006C35, IW);
  VramFree(menu->s210.graphics.dest);
  TIME(0x080115DA, 0x080115E4, 0x08006C35, IW);
  VramFree(menu->s240.graphics.dest);
  TIME(0x080115E6, 0x080115F0, 0x08006C35, IW);
  VramFree(menu->s270.graphics.dest);
  TIME(0x080115F2, 0x080115FC, 0x08006C35, IW);
  VramFree(menu->s2A0.graphics.dest);
  TIME(0x080115FE, 0x08011608, 0x08006C35, IW);
  VramFree(menu->s2D0.graphics.dest);
  TIME(0x0801160A, 0x08011614, 0x08006C35, IW);
  VramFree(menu->s300.graphics.dest);
  TIME(0x08011616, 0x0801161A, BACK);
}

/** OptionsSelectPlayerData, 0x08011620: the player data menu. */
void OptionsSelectPlayerData(void) {
  TaskDestroy(gCurTask);
  CreatePlayerDataMenu();
}

/** OptionsSelectDifficulty, 0x08011638: the difficulty's line picked. */
void OptionsSelectDifficulty(void) {
  gCurTask->main = CODE(Task_OptionsDifficulty);
  DrawOptionsMenu();
}

/** OptionsSelectTimeUp, 0x08011654: the time limit's line picked. */
void OptionsSelectTimeUp(void) {
  gCurTask->main = CODE(Task_OptionsTimeUp);
  DrawOptionsMenu();
}

/** OptionsSelectSoundTest, 0x08011670: the sound test, with the character select's song stopped. */
void OptionsSelectSoundTest(void) {
  TIME(0x08011670, 0x08011676, 0x080978B1);
  m4aSongNumStop(3U);
  TIME(0x08011678, 0x0801167E, 0x08001621, IW);
  TaskDestroy(gCurTask);
  TIME(0x08011680, 0x08011682, 0x0805EAB5);
  CreateSoundTest();
  TIME(0x08011684, 0x08011686, BACK);
}

/** OptionsSelectLanguage, 0x0801168C: the language screen, with every task ended and nothing left to copy or draw. */
void OptionsSelectLanguage(void) {
  TasksDestroyInPriorityRange(0, 0xFFFF);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
  CreateEditLanguageScreen(0U);
}

/** OptionsSelectButtonConfig, 0x080116D0: the buttons' line picked. */
void OptionsSelectButtonConfig(void) {
  gCurTask->main = CODE(Task_OptionsButtonConfig);
  DrawOptionsMenu();
}

/** OptionsSelectEnd, 0x080116EC: the fade turned round, to black. */
void OptionsSelectEnd(void) {
  struct OptionsMenu *menu = TASK_DATA(gCurTask);
  struct StrcUi_805423C *unk330 = &menu->unk330;

  unk330->unk4 = 1;
  unk330->unk6 = 0;
  sub_805423C(unk330);

  gCurTask->main = CODE(Task_OptionsFadeOut);
  DrawOptionsMenu();
}

/** Task_OptionsFadeOut, 0x08011720: the menu fading out, then every song stopped. */
void Task_OptionsFadeOut(void) {
  struct OptionsMenu *menu = TASK_DATA(gCurTask);
  struct StrcUi_805423C *unk330 = &menu->unk330;

  if (sub_805423C(unk330)) {
    m4aMPlayAllStop();
    m4aSoundVSyncOff();
    gCurTask->main = CODE(Task_OptionsLeave);
  }
  DrawOptionsMenu();
}

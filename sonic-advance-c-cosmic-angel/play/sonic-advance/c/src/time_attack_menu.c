// The Time Attack menu, from the main menu: starting a run or looking at the records, with the line picked shown by
// a band of words that slides by, and what each of the two opens.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "ui.h"

void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
void m4aSongNumStartOrContinue(u16 n);
void CreateMainMenu(u32 param0);
void CreateCharacterSelectionScreen(u8 selectedCharacter);
void CreateCourseSelect(u8 records);

void Task_TimeAttackMenu(void);
void Task_TimeAttackMenuInput(void);
void LeaveTimeAttackMenu(void);

#define MUS_CHARACTER_SELECTION 3
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define A_BUTTON 0x0001
#define B_BUTTON 0x0002
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define GAME_MODE_SINGLE_PLAYER 0
#define GAME_MODE_TIME_ATTACK 1
#define NUM_LANGUAGES 2
#define NUM_TIME_ATTACK_ITEMS 2
// the bar behind the line picked
#define ANIM_TIME_ATTACK_BAR 860
// how a leave was asked for: the line picked, or back to the main menu
#define LEAVE_PICKED 1
#define LEAVE_BACK 2

/** The menu's task: its fade, the line's words and the bar behind them, how far the words have slid, the line picked,
 *  and how it is left. */
struct TimeAttackMenu {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Sprite words;
  /* 0x3C */ struct Sprite bar;
  /* 0x6C */ s16 unk6C;
  /* 0x70 */ s32 slide;
  /* 0x74 */ u8 item;
  /* 0x76 */ s16 leave;
};

/** The words' animation in each language, each line's picture of it in each language, and what each line opens. */
extern const u16 gUnknown_080B8364[NUM_LANGUAGES];
extern const u8 gUnknown_080B8368[NUM_TIME_ATTACK_ITEMS][NUM_LANGUAGES];
extern void (*const gUnknown_080B836C[NUM_TIME_ATTACK_ITEMS])(void);
/** The background's colours, tiles and layout, in Japanese and in English. */
extern const u16 gUnknown_086959D0[];
extern const u8 gUnknown_08695BD0[];
extern const u8 gUnknown_08697810[];
extern const u16 gUnknown_08697D10[];
extern const u8 gUnknown_08697F10[];
extern const u8 gUnknown_08699FD0[];

/** CreateTimeAttackMenu, 0x08010078: the menu's screen and task, its words and the bar behind them, its background in
 *  the save's language, the first step of its fade and its song. */
void CreateTimeAttackMenu(void) {
  struct Strc_80528AC gfx;
  struct Task *t;
  struct TimeAttackMenu *menu;
  struct Sprite *s;

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0xF84;
  gBgScrollRegs[0][1] = 0;

  t = TaskCreate(CODE(Task_TimeAttackMenu), sizeof(struct TimeAttackMenu), 0x2000U, 0U, NULL);
  menu = TASK_DATA(t);
  menu->slide = 0;
  menu->unk6C = 0;
  menu->item = 0;
  menu->leave = 0;

  s = &menu->words;
  s->x = 224;
  s->y = 64;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8364[gLoadedSaveGame.uiLanguage];
  s->variant = gUnknown_080B8368[0][gLoadedSaveGame.uiLanguage];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  s = &menu->bar;
  s->x = 0;
  s->y = 64;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2000);
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TIME_ATTACK_BAR;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  sub_80535FC();
  UiGfxStackInit();
  gfx.uiGfxID = 128;
  gfx.unk2B = 0;

  if (gLoadedSaveGame.uiLanguage != 0) {
    gfx.tiles = gUnknown_08697F10;
    gfx.palette = gUnknown_08697D10;
    gfx.layout = gUnknown_08699FD0;
    gfx.tilesSize = 0x20C0;
    gfx.paletteSize = 0x200;
    gfx.layoutSize = 0x500;
  } else {
    gfx.tiles = gUnknown_08695BD0;
    gfx.palette = gUnknown_086959D0;
    gfx.layout = gUnknown_08697810;
    gfx.tilesSize = 0x1C40;
    gfx.paletteSize = 0x200;
    gfx.layoutSize = 0x500;
  }

  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 0x15;
  sub_80528AC(&gfx);

  menu->fade.unk0 = 0;
  menu->fade.unk2 = 1;
  menu->fade.unk4 = 2;
  menu->fade.unk6 = 0;
  menu->fade.unk8 = 0x200;
  menu->fade.unkA = 0x10;
  sub_805423C(&menu->fade);

  m4aSongNumStartOrContinue(MUS_CHARACTER_SELECTION);
}

/** Task_TimeAttackMenu, 0x08010278: the menu while it fades in: its words slide by, over and over, on the bar, and no
 *  key does anything yet. */
void Task_TimeAttackMenu(void) {
  struct Sprite *s;
  s32 slid;
  u8 i;
  struct TimeAttackMenu *menu = TASK_DATA(gCurTask);

  menu->slide += 0x80;
  if (menu->slide > 0x8000) {
    menu->slide -= 0x8000;
  }

  s = &menu->words;
  s->y = menu->item * 24 + 64;
  menu->words.variant = gUnknown_080B8368[menu->item][gLoadedSaveGame.uiLanguage];
  UpdateSpriteAnimation(s);

  for (slid = (menu->slide >> 8) - 128; 224 - slid > 0; slid += 128) {
    s->x = 224 - slid;
    DisplaySprite(s);
  }

  s = &menu->bar;
  s->y = menu->item * 24 + 54;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }

  if (sub_805423C(&menu->fade)) {
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    gCurTask->main = CODE(Task_TimeAttackMenuInput);
  }
}

/** Task_TimeAttackMenuInput, 0x08010394: the menu taking keys: up and down change the line, A picks it and B goes back, each with
 *  its sound, and once the fade out is over the line's screen or the main menu opens. */
void Task_TimeAttackMenuInput(void) {
  struct Sprite *s;
  s32 slid;
  s16 mode;
  u8 i;
  struct TimeAttackMenu *menu = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &menu->fade;

  mode = fade->unk4;
  if (mode != 1) {
    if (DPAD_UP & gRepeatedKeys) {
      menu->slide = 0;
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      menu->item--;
      if (menu->item > 1U) {
        menu->item = 1;
      }
    } else if (DPAD_DOWN & gRepeatedKeys) {
      menu->slide = 0;
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      menu->item++;
      if (menu->item > 1U) {
        menu->item = (s8)0;
      }
    }

    if (gPressedKeys & A_BUTTON) {
      fade->unk4 = 1;
      fade->unk6 = 0;
      menu->leave = LEAVE_PICKED;
      m4aSongNumStart(SE_SELECT);
    } else if (gPressedKeys & B_BUTTON) {
      fade->unk4 = 1;
      fade->unk6 = 0;
      menu->leave = LEAVE_BACK;
      m4aSongNumStart(SE_RETURN);
    }
  } else if (sub_805423C(&menu->fade)) {
    mode &= menu->leave;
    if (mode & menu->leave) {
      CALL(gUnknown_080B836C[menu->item])();
      return;
    }

    LeaveTimeAttackMenu();
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    return;
  }

  menu->slide += 0x80;
  if (menu->slide > 0x8000) {
    menu->slide -= 0x8000;
  }

  s = &menu->words;
  s->y = menu->item * 24 + 64;
  s->variant = gUnknown_080B8368[menu->item][gLoadedSaveGame.uiLanguage];
  UpdateSpriteAnimation(s);

  for (slid = (menu->slide >> 8) - 128; 224 - slid > 0; slid += 128) {
    s->x = 224 - slid;
    DisplaySprite(s);
  }

  s = &menu->bar;
  s->y = menu->item * 24 + 54;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }
}

/** LeaveTimeAttackMenu, 0x08010550: back to the main menu, with the fade off and the first background's tiles to be cleared. */
void LeaveTimeAttackMenu(void) {
  gDispCnt &= 0x1FFF;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  gBgSprites_Unknown1[0] = 0;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = 0xFF;
  gBgSprites_Unknown2[0][3] = 0x20;
  TaskDestroy(gCurTask);
  CreateMainMenu(1);
}

/** TimeAttack_CreateStartMenu, 0x080105A4: the menu's first line: a Time Attack run, from the character select. */
void TimeAttack_CreateStartMenu(void) {
  gGameMode = GAME_MODE_TIME_ATTACK;
  TaskDestroy(gCurTask);
  CreateCharacterSelectionScreen(0);
}

/** TimeAttack_CreateRecordsMenu, 0x080105C8: the menu's second line: the records, from every zone's course select. */
void TimeAttack_CreateRecordsMenu(void) {
  gGameMode = GAME_MODE_SINGLE_PLAYER;
  TaskDestroy(gCurTask);
  CreateCourseSelect(1);
}

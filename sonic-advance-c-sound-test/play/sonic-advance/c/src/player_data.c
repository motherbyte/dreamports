// The player's data, from the Options menu: the name, which opens the name entry, the record of games over the link, and
// the way back.
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "ui.h"
#include "ui_draw.h"

void m4aSongNumStart(u16 n);
void CreateOptionsMenu(void);
void CreatePlayerNameInputMenu(void);
void CreateVsRecord(void);

#define MUS_PLAYER_DATA 48
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define A_BUTTON 0x0001
#define B_BUTTON 0x0002
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define NUM_LANGUAGES 2
#define NAME_LENGTH 6
// the menu's lines, in their order: the name, the record, and the way back
#define NUM_LINES 3

/** The menu's task: the cursor, its lines, the letters' tiles, its fade, where the name's letters go, the buttons that
 *  picked, the line chosen, and whether it's picked. */
struct PlayerDataMenu {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct Sprite s2[NUM_LINES + 1];
  /* 0x0F0 */ struct StrcUi_805423C strcF0;
  /* 0x0FC */ struct GameOverB unkFC;
  /* 0x114 */ u16 pressedKeys;
  /* 0x116 */ u16 unk116;
  /* 0x118 */ u8 unk118;
  /* 0x119 */ u8 unk119;
  /* 0x11A */ u8 filler11A[2];
};

/** One of the menus' sets of tiles: the tiles, their colours, and where a picture made of them is. */
struct UiGraphics {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ s32 unkC;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 unk14;
  /* 0x18 */ s32 unk18;
};

extern const struct UiGraphics gUiGraphics[];
/** The lines' animation in each language, each line's picture, how far down it is and how many tiles it takes, and what
 *  it opens. */
extern const u16 gUnknown_080B83C8[NUM_LANGUAGES];
extern const u8 gUnknown_080B83CC[NUM_LINES];
extern const u8 gUnknown_080B83CF[NUM_LINES];
extern const u8 gUnknown_080B83D2[NUM_LINES];
extern void (*const sPlayerDataSelectFuncs[NUM_LINES])(void);
/** The background's colours and tiles, and its layout in English and in Japanese. */
extern const u16 gUnknown_086C5C10[16];
extern const u8 gUnknown_086C5C30[0xBA0];
extern const u8 gUnknown_086C67D0[0x500];
extern const u8 gUnknown_086C6CD0[0x500];

void Task_PlayerDataMenuInit(void);
void TaskDestructor_PlayerDataMenu(struct Task *t);
void DrawPlayerDataMenu(void);
void PlayerDataSelectOK(void);

/** CreatePlayerDataMenu, 0x0801175C: the menu's screen and task: the cursor, its three lines in the save's language, its
 *  background and letters, the name with whatever isn't a letter made a space, the first step of its fade and its
 *  song. */
void CreatePlayerDataMenu(void) {
  struct Strc_80528AC sp4;
  struct Sprite *s;
  struct StrcUi_805423C *temp_r4;
  u8 i;
  struct Task *t;
  struct PlayerDataMenu *menu;

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1B04;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  t = TaskCreate(CODE(Task_PlayerDataMenuInit), sizeof(struct PlayerDataMenu), 0x2000U, 0U,
                 CODE(TaskDestructor_PlayerDataMenu));

  menu = TASK_DATA(t);
  s = &menu->s;
  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(22);
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = 857;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_LINES; i++) {
    s = &menu->s2[i];
    s->x = 25;
    s->y = gUnknown_080B83CF[i];
    s->graphics.dest = VramMalloc(gUnknown_080B83D2[i]);
    s->oamFlags = SPRITE_OAM_ORDER(15);
    s->graphics.size = 0;
    s->graphics.anim = gUnknown_080B83C8[gLoadedSaveGame.uiLanguage];
    s->variant = gUnknown_080B83CC[i];
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    UpdateSpriteAnimation(s);
  }

  menu->unk116 = 0;
  menu->unk118 = 0;
  menu->unk119 = 0;
  menu->pressedKeys = 0;

  sub_80535FC();
  UiGfxStackInit();

  sp4.uiGfxID = 128;
  sp4.unk2B = 0;
  sp4.tiles = gUnknown_086C5C30;
  sp4.tilesSize = sizeof(gUnknown_086C5C30);
  sp4.palette = gUnknown_086C5C10;
  sp4.paletteSize = sizeof(gUnknown_086C5C10);
  if (gLoadedSaveGame.uiLanguage == 0) {
    sp4.layout = gUnknown_086C6CD0;
    sp4.layoutSize = sizeof(gUnknown_086C6CD0);
  } else {
    sp4.layout = gUnknown_086C67D0;
    sp4.layoutSize = sizeof(gUnknown_086C67D0);
  }
  sp4.unk28 = 0;
  sp4.unk29 = 0;
  sp4.unk2A = 0x15;
  sub_80528AC(&sp4);

  sp4.uiGfxID = 0;
  sp4.unk2B = 1;
  sp4.tiles = gUiGraphics[sp4.uiGfxID].tiles;
  sp4.palette = gUiGraphics[sp4.uiGfxID].palette;
  sp4.vramC = VramMalloc(0xE0U);
  sp4.tilesSize = 0x1C00;
  sp4.paletteSize = 0x20;
  sp4.unk28 = 1;
  sp4.unk2A = 0xD;
  sp4.unk0.unk4 = gUiGraphics[sp4.uiGfxID].unk8;
  sp4.unk0.unk8 = gUiGraphics[sp4.uiGfxID].unkC;
  sp4.unk0.unk9 = gUiGraphics[sp4.uiGfxID].unk10;
  sp4.unk0.unkA = gUiGraphics[sp4.uiGfxID].unk14;
  sp4.unk0.unkB = gUiGraphics[sp4.uiGfxID].unk18;
  sub_80528AC(&sp4);

  s = &menu->s2[NUM_LINES];
  s->graphics.dest = sp4.vramC;
  sp4.uiGfxID = 60;
  sp4.unk2B = 2;
  sp4.tiles = gUiGraphics[sp4.uiGfxID].tiles;
  sp4.palette = gUiGraphics[sp4.uiGfxID].palette;
  sp4.vramC = s->graphics.dest;
  sp4.tilesSize = 0x20;
  sp4.paletteSize = 0x20;
  sp4.unk28 = 1;
  sp4.unk2A = 0xC;
  sp4.unk0.unk4 = gUiGraphics[sp4.uiGfxID].unk8;
  sp4.unk0.unk8 = gUiGraphics[sp4.uiGfxID].unkC;
  sp4.unk0.unk9 = gUiGraphics[sp4.uiGfxID].unk10;
  sp4.unk0.unkA = gUiGraphics[sp4.uiGfxID].unk14;
  sp4.unk0.unkB = gUiGraphics[sp4.uiGfxID].unk18;
  sub_80528AC(&sp4);

  menu->unkFC.qUnkA = 0x8C;
  menu->unkFC.unkC = 0x3D;
  menu->unkFC.unkE = 1;
  menu->unkFC.unk10 = 1;
  menu->unkFC.unk12 = 1;
  menu->unkFC.unk16 = 1;
  menu->unkFC.unk8 = 0;

  i = 0;
  temp_r4 = &menu->strcF0;
  for (i = 0; i < NAME_LENGTH; i++) {
    if ((u8)(gLoadedSaveGame.playerName[i] - 0x20) > 105) {
      gLoadedSaveGame.playerName[i] = 0x20;
    }
  }

  temp_r4->unk0 = 0;
  temp_r4->unk2 = 1;
  temp_r4->unk4 = 2;
  temp_r4->unk6 = 0;
  temp_r4->unk8 = 0x100;
  temp_r4->unkA = 0x10;
  sub_805423C(temp_r4);
  m4aSongNumStart(MUS_PLAYER_DATA);
}

/** Task_PlayerDataMenuInit, 0x08011B30: once faded in, up and down move the cursor, round from one end to the other, and
 *  A or B fades the menu out, to what the line opens or back to the Options menu. */
void Task_PlayerDataMenuInit(void) {
  struct StrcUi_805423C *temp_r5;
  struct PlayerDataMenu *menu = TASK_DATA(gCurTask);

  temp_r5 = &menu->strcF0;
  if (sub_805423C(temp_r5) != 0) {
    if ((s16)temp_r5->unk4 == 2) {
      u16 up = DPAD_UP & gRepeatedKeys;
      if (up) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        --menu->unk118;
        if (menu->unk118 > 2U) {
          menu->unk118 = (u8)2;
        }
      } else if (DPAD_DOWN & gRepeatedKeys) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        menu->unk118++;
        if (menu->unk118 > 2U) {
          menu->unk118 = (u8)0;
        }
      }
      if (gPressedKeys & (A_BUTTON | B_BUTTON)) {
        menu->pressedKeys = gPressedKeys;
        temp_r5->unk4 = 1;
        temp_r5->unk6 = 0;
        if (gPressedKeys & A_BUTTON) {
          m4aSongNumStart(SE_SELECT);
        } else {
          m4aSongNumStart(SE_RETURN);
        }
      }
    } else {
      if (A_BUTTON & menu->pressedKeys) {
        menu->unk119 = 1;
        CALL(sPlayerDataSelectFuncs[menu->unk118])();
        return;
      } else {
        if (B_BUTTON & menu->pressedKeys) {
          PlayerDataSelectOK();
          return;
        }
      }
    }
  }

  DrawPlayerDataMenu();
}

/** DrawPlayerDataMenu, 0x08011C48: the cursor, the lines, the chosen one further right and lit once picked, and the
 *  name's six letters, the small ones lower. */
void DrawPlayerDataMenu(void) {
  struct Sprite *s;
  u8 i;

  struct PlayerDataMenu *menu = TASK_DATA(gCurTask);
  s = &menu->s;

  s->x = 9;
  s->y = gUnknown_080B83CF[menu->unk118] + (s16)-2;
  DisplaySprite(s);

  for (i = 0; i < NUM_LINES; i++) {
    s = &menu->s2[i];
    if (menu->unk118 == i) {
      s->x = 30;

      if (menu->unk119 != 0) {
        s->palId = 1;
      } else {
        s->palId = 0;
      }
    } else {
      s->x = 25;
    }
    s->y = gUnknown_080B83CF[i];

    DisplaySprite(s);
  }

  for (i = 0; i < NAME_LENGTH; i++) {
    menu->unkFC.qUnkA = (u16)((i * 8) + 0x9F);
    menu->unkFC.unkC = 60;

    if ((u8)(gLoadedSaveGame.playerName[i] - 0x70) <= 25) {
      menu->unkFC.unkC = 0x44;
    }

    sub_8052F78((const char *)&gLoadedSaveGame.playerName[i], &menu->unkFC);
  }
}

/** PlayerDataSelectName, 0x08011D3C: the name's line picked: the name entry. */
void PlayerDataSelectName(void) {
  TaskDestroy(gCurTask);
  CreatePlayerNameInputMenu();
}

/** PlayerDataSelectVsRecord, 0x08011D54: the record's line picked. */
void PlayerDataSelectVsRecord(void) {
  TaskDestroy(gCurTask);
  CreateVsRecord();
}

/** PlayerDataSelectOK, 0x08011D6C: back to the Options menu. */
void PlayerDataSelectOK(void) {
  TaskDestroy(gCurTask);
  CreateOptionsMenu();
}

/** TaskDestructor_PlayerDataMenu, 0x08011D84: the menu gone, its sprites' tiles given back. */
void TaskDestructor_PlayerDataMenu(struct Task *t) {
  struct PlayerDataMenu *menu;
  u8 i;

  menu = TASK_DATA(t);
  VramFree(menu->s.graphics.dest);

  for (i = 0; i < NUM_LINES + 1; i++) {
    VramFree(menu->s2[i].graphics.dest);
  }
}

// Two screens nothing in the game opens: a level select, a number that Left and Right change and A starts, and a word
// written while the cartridge's flash memory was tried. Their letters' tiles aren't in this copy: the address their
// font was at holds Tiny Chao Garden's program.
#include "bg_anim.h"
#include "core.h"
#include "logos.h"
#include "stage_init.h"
#include "multiplayer_lobby.h"
#include "task.h"

#define R_BUTTON 0x0100
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define RGB_WHITE 0x7FFF
#define MUS_CHARACTER_SELECTION 3
#define SE_SELECT 106
#define SE_RETURN 107
#define TILE_BYTES 32
#define FIRST_TILES (VRAM + 0x4000 + TILE_BYTES)
#define NUM_LEVELS 18
#define LEVEL_CHOSEN 81
#define LEVEL_AGREED 82

/** What the level select keeps: where its next letters' tiles go, and the number. */
struct LevelSelect {
  /* 0x00 */ u8 *vram;
  /* 0x04 */ u16 unk4;
  /* 0x06 */ u8 level;
};

/** What the consoles of a linked game tell each other here: a word that says what, and the number. */
struct LevelMessage {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 level;
  /* 0x03 */ u8 filler3[17];
};

extern const u8 gUnknown_0809BE78[];
/** "STAGE". */
extern const u8 gUnknown_080B8348[];
/** The flash memory's word, partly in Japanese. */
extern const u8 gUnknown_080B83E8[];

void m4aSongNumStop(u16 n);
void CreateCharacterSelectionScreen(u8 selectedCharacter);
void CreateStaffCredits(void);
void CreateCongratulationsAnimation(void);
void CreateTrueEnding(void);
void CreateMultiplayerResultsScreen(u8 mode);
void CreateMultipackOutcomeScreen(u8 outcome);
void CreateSpecialStage(void);
void numToASCII(u8 *digits, u16 number);
void CreateUnusedLevelSelect(void);
void Task_Poll(void);
void Task_CreateMultiplayer(void);
void Task_CreateSelectedTask(void);
void Task_UnusedLevelSelectInit(void);
void CreateUnusedFlashTask(void);
void Task_UnusedFlashTask(void);
void DestroyUnusedFlashTask(void);

/** numToASCII, 0x0800344C: a number's four digits, in base 16, as text. */
void numToASCII(u8 *digits, u16 number) {
  u8 i;

  for (i = 0; i < 4; number <<= 4, i++) {
    u16 value = (number & 0xF000) >> 12;

    if (value > 9) digits[i] = value + 87;
    else digits[i] = value + '0';
  }
  digits[i] = 0;
}

/** CreateUnusedLevelSelect, 0x0800E0C4: the level select's screen and task. */
void CreateUnusedLevelSelect(void) {
  struct Task *t = TaskCreate(CODE(Task_UnusedLevelSelectInit), sizeof(struct LevelSelect), 0x2000, 0, NULL);

  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  {
    struct LevelSelect *select = TASK_DATA(t);

    gDispCnt = DISPCNT_BG0_ON | DISPCNT_OBJ_1D_MAP;
    gBgCntRegs[0] = 0x1F06;
    select->unk4 = 0;
    select->level = 0;
    select->vram = (u8 *)FIRST_TILES;
  }
}

/** Task_Poll, 0x0800E128: A or Start takes the number, B goes to the character select, and Left and Right change it. */
void Task_Poll(void) {
  u8 digits[5];
  struct LevelSelect *select = TASK_DATA(gCurTask);

  if (gPressedKeys & (START_BUTTON | A_BUTTON)) {
    m4aSongNumStart(SE_SELECT);
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x20;

    if (gGameMode > 1) gCurTask->main = CODE(Task_CreateMultiplayer);
    else gCurTask->main = CODE(Task_CreateSelectedTask);
  } else if (gPressedKeys & B_BUTTON) {
    m4aSongNumStart(SE_RETURN);
    TaskDestroy(gCurTask);
    CreateCharacterSelectionScreen(0);
    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x20;
  } else {
    if (gRepeatedKeys & DPAD_LEFT) select->level++;
    else if (gRepeatedKeys & DPAD_RIGHT) select->level--;

    numToASCII(digits, select->level);
    sub_80031E8(select->vram, gUnknown_0809BE78, 12, 14, 0, digits, 0);
  }
}

/** Task_CreateMultiplayer, 0x0800E220: with consoles linked, the number is started once all of them have one. */
void Task_CreateMultiplayer(void) {
  struct LevelSelect *select = TASK_DATA(gCurTask);
  struct LevelMessage *send, *message;
  bool32 parent;

  CHECK_LINK();

  message = (struct LevelMessage *)gMultiSioRecv;
  if (message->kind == LEVEL_AGREED) {
    select->level = message->level;
    gCurTask->main = CODE(Task_CreateSelectedTask);
    return;
  }

  message = (struct LevelMessage *)gMultiSioSend;
  message->kind = LEVEL_CHOSEN;
  message->level = select->level;

  parent = gMultiSioStatusFlags & 0x80;
  send = (struct LevelMessage *)gMultiSioSend;
  if (parent) {
    u8 j;

    for (j = 0; j < 4; j++) {
      if (PLAYER_CONNECTED(j)) {
        message = &((struct LevelMessage *)gMultiSioRecv)[j];
        if (message->kind != LEVEL_CHOSEN) return;
      }
    }
    send->kind = LEVEL_AGREED;
  }
}

/** Task_CreateSelectedTask, 0x0800E34C: what the number stands for: an act, its special stage with R held, or, from 248
 *  up, the linked games' screens and the endings. */
void Task_CreateSelectedTask(void) {
  struct LevelSelect *select = TASK_DATA(gCurTask);
  u8 level = select->level;

#ifndef MATCHING
  extern void sa_ach_from_debug_menu(void);
  sa_ach_from_debug_menu();
#endif
  TaskDestroy(gCurTask);

  if (level == 0) {
    gCurrentLevel = 0;
    ApplyGameStageSettingsAndStart();
  } else if (level == 0xFF) {
    CreateStaffCredits();
  } else if (level == 0xFE) {
    CreateCongratulationsAnimation();
  } else if (level == 0xFD) {
    CreateTrueEnding();
  } else if (level == 0xFC) {
    CreateMultiplayerResultsScreen(0);
  } else if (level == 0xFB) {
    CreateMultiplayerResultsScreen(1);
  } else if (level == 0xFA) {
    CreateMultiplayerResultsScreen(2);
  } else if (level == 0xF9) {
    CreateMultipackOutcomeScreen(0);
  } else if (level == 0xF8) {
    CreateMultipackOutcomeScreen(1);
  } else if (level < NUM_LEVELS + 1) {
    gCurrentLevel = level - 1;
    if (!(gInput & R_BUTTON)) ApplyGameStageSettingsAndStart();
    else CreateSpecialStage();
  }
}

/** Task_UnusedLevelSelectInit, 0x0800E404: "STAGE" is written, in white. */
void Task_UnusedLevelSelectInit(void) {
  struct LevelSelect *select = TASK_DATA(gCurTask);

  gBgPalette[1] = RGB_WHITE;
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
  select->vram += sub_80031E8(select->vram, gUnknown_0809BE78, 6, 14, 0, gUnknown_080B8348, 0);
  gCurTask->main = CODE(Task_Poll);
  CALL(gCurTask->main)();
}

/** CreateUnusedFlashTask, 0x08012F9C: the flash memory's screen and task. */
void CreateUnusedFlashTask(void) {
  gDispCnt = DISPCNT_BG2_ON | DISPCNT_OBJ_1D_MAP;
  gBgCntRegs[2] = 0x1E01;
  DMA3_FILL32(0, VRAM, 2 * TILE_BYTES);
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = 0xFF;
  gBgSprites_Unknown2[2][3] = 0x40;
  TaskCreate(CODE(Task_UnusedFlashTask), 0, 0x1000, 0, NULL);
  gBgPalette[1] = RGB_WHITE;
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
}

/** Task_UnusedFlashTask, 0x0801302C: its word is written every frame until A. */
void Task_UnusedFlashTask(void) {
  sub_80031E8((void *)(VRAM + TILE_BYTES), gUnknown_0809BE78, 1, 10, 2, gUnknown_080B83E8, 0);
  if (gPressedKeys & A_BUTTON) DestroyUnusedFlashTask();
}

/** DestroyUnusedFlashTask, 0x08013070: then SEGA's logo opens the game. */
void DestroyUnusedFlashTask(void) {
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = 0xFF;
  gBgSprites_Unknown2[2][3] = 0x20;
  TaskDestroy(gCurTask);
  CreateSegaLogo();
}

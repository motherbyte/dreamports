// The multiplayer mode select: one Game Pak each or one for all, its fades, and with one each the wait until every
// console on the link is there and the first one starts the game.
#include "multiplayer_mode_select.h"
#include "background.h"
#include "core.h"
#include "dma.h"
#include "multi_sio.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "time.h"
#include "time_link.h"

void m4aSongNumStartOrChange(u16 song);
void m4aSongNumStop(u16 n);
void MultiSioStart(void);
void MultiSioStop(void);
void CreatePlayerNameInputMenu(void);
void CreateMainMenu(u32 param0);
void CreateMultipackOutcomeScreen(u8 outcome);
void LinkCommunicationError(void);

void Task_800E868(void);
void ModeSelect_InitMultiPak(void);
void Task_MultiPak(void);
void Task_800F058(void);

#define MUS_CHARACTER_SELECTION 3
#define MUS_VS_PLEASE_WAIT 5
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define GAME_MODE_RACE 2
#define IS_MULTI_PLAYER (gGameMode > 1)
#define ANIM_SELECTED_LINE 860
#define ANIM_PLEASE_WAIT 886
#define ANIM_PLAYERS_FOUND 889
#define TILEMAP_MODE_SELECT 76
#define TILEMAP_WAIT 80
// what a console sends while it waits, once the first one starts, and once it has heard all the others
#define PACKET_WAITING 0x10
#define PACKET_STARTING 0x11
#define PACKET_STARTED 0x12
// how many frames a console may say nothing
#define MAX_MISSING_HEARTBEATS 180

/** Each language's pictures: the two modes, the waiting title, and "press Start". */
extern const u16 gUnknown_080B8350[2];
extern const u16 gUnknown_080B8354[2];
extern const u16 gUnknown_080B8358[2];
/** What each mode does next. */
extern const TaskMain gUnknown_080B835C[NUM_PAK_MODES];
/** Where each other console's player goes on this one's screen, or 0xFF. */
extern u8 gUnknown_03005008[MAX_PLAYERS];

/** Leaves everything for the screen that says the link failed. */
#define LINK_ERROR()                                         \
  {                                                          \
    TasksDestroyInPriorityRange(0, 0xFFFF);                  \
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex; \
    gBgSpritesCount = 0;                                     \
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;   \
    LinkCommunicationError();                                \
  }

/** Has the first background's map emptied. */
#define CLEAR_BACKGROUND_0()        \
  {                                 \
    gBgSprites_Unknown1[0] = 0;     \
    gBgSprites_Unknown2[0][0] = 0;  \
    gBgSprites_Unknown2[0][1] = 0;  \
    gBgSprites_Unknown2[0][2] = -1; \
    gBgSprites_Unknown2[0][3] = 32; \
  }

/** CreateMultiplayerModeSelectScreen, 0x0800E470: the mode select's screen, song and task, or the player's name first
 *  when the save has none yet. */
void CreateMultiplayerModeSelectScreen(void) {
  struct Sprite *s;
  struct ModeSelect *select;
  struct Background *bg;

  TIME(0x0800E470, 0x0800E482, gLoadedSaveGame.unk4 != 0 ? 0x0800E4A1u : 0x0800E485u, IW);
  if (gLoadedSaveGame.unk4 == 0) {
    TIME(0x0800E484, 0x0800E488, 0x08097811u);
    m4aSongNumStartOrChange(MUS_CHARACTER_SELECTION);
    gGameMode = GAME_MODE_RACE;
    TIME(0x0800E48A, 0x0800E492, 0x0805832Du, IW);
    CreatePlayerNameInputMenu();
    TIME(0x0800E494, 0x0800E494, 0x0800E5DBu);
    TIME(0x0800E5DA, 0x0800E5E8, BACK);
    return;
  }

  gDispCnt = 0x1141;
  gBgCntRegs[0] = 0x1E03;
  TIME(0x0800E4A0, 0x0800E4C4, 0x08001589u, IW, IW);
  select = TASK_DATA(TaskCreate(CODE(Task_MultiplayerModeSelectScreenInit), sizeof(struct ModeSelect), 0x2000, 0, NULL));
  select->unk200 = 0;
  select->mode = PAK_MODE_MULTI;
  select->qScroll = 0;
  select->qFade = 16 << 8;

  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldY = 16;

  s = &select->s[0];
  s->x = 232;
  s->y = 64;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8350[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800E4C6, 0x0800E550, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW,
       IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &select->s[1];
  s->x = 0;
  s->y = 64;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x840);
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SELECTED_LINE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800E552, 0x0800E59C, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  bg = &select->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = gLoadedSaveGame.uiLanguage + TILEMAP_MODE_SELECT;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  TIME(0x0800E59E, 0x0800E5D2, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  TIME(0x0800E5D4, 0x0800E5D8, 0x08097811u);
  m4aSongNumStartOrChange(MUS_CHARACTER_SELECTION);
}

/** Task_800E648, 0x0800E648: the mode select, taking keys: up and down change the mode, A picks it, with the link's
 *  packets emptied, and B goes back, with the link stopped. */
void Task_800E648(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  TIME(0x0800E648, 0x0800E666, !(gRepeatedKeys & DPAD_UP) ? 0x0800E6A1u : 0x0800E669u, IW, IW, IW);
  if (gRepeatedKeys & DPAD_UP) {
    TIME(0x0800E668, 0x0800E66C, 0x080977E5u);
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    TIME(0x0800E66E, 0x0800E67E, (u8)(select->mode - 1) <= 1 ? 0x0800E685u : 0x0800E681u, IW, IW);
    if (--select->mode >= NUM_PAK_MODES) {
      TIME(0x0800E680, 0x0800E682, 0x0800E685u, IW);
      select->mode = PAK_MODE_SINGLE;
    }
    TIME(0x0800E684, 0x0800E68C, 0x0800E6C9u, IW);
    select->qScroll = 0;
  } else if (gRepeatedKeys & DPAD_DOWN) {
    TIME(0x0800E6A0, 0x0800E6A6, 0x0800E6A9u);
    TIME(0x0800E6A8, 0x0800E6AC, 0x080977E5u);
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    TIME(0x0800E6AE, 0x0800E6BE, (u8)(select->mode + 1) <= 1 ? 0x0800E6C3u : 0x0800E6C1u, IW, IW);
    if (++select->mode >= NUM_PAK_MODES) {
      TIME(0x0800E6C0, 0x0800E6C0, 0x0800E6C3u, IW);
      select->mode = PAK_MODE_MULTI;
    }
    TIME(0x0800E6C2, 0x0800E6C6, 0x0800E6C9u, IW);
    select->qScroll = 0;
  }
#ifndef MATCHING
  else TIME(0x0800E6A0, 0x0800E6A6, 0x0800E6C9u);
#endif
#ifndef MATCHING

  TIME(0x0800E6C8, 0x0800E6D2, !(gPressedKeys & A_BUTTON) ? 0x0800E745u : 0x0800E6D5u, IW);
  if (!(gPressedKeys & A_BUTTON)) TIME(0x0800E744, 0x0800E74A, !(gPressedKeys & B_BUTTON) ? 0x0800E777u : 0x0800E74Du);
#endif

  if (gPressedKeys & A_BUTTON) {
    select->leaving = 0;
    TIME(0x0800E6D4, 0x0800E6E0, 0x080977E5u, IW);
    m4aSongNumStart(SE_SELECT);
    DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
    DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
    gBldRegs.bldCnt = 0xFF;
    gCurTask->main = CODE(Task_800E868);
    TIME(0x0800E6E2, 0x0800E712, 0x0800E777u, DMA3, DMA3, IW, IW, IW);
  } else if (gPressedKeys & B_BUTTON) {
    s32 leaving = 1;
    select->leaving = leaving;
    gMultiSioEnabled = FALSE;
    TIME(0x0800E74C, 0x0800E75A, 0x080070C1u, IW, IW);
    MultiSioStop();
    TIME(0x0800E75C, 0x0800E760, 0x08006C61u);
    MultiSioInit(0);
    gCurTask->main = CODE(Task_800E868);
    TIME(0x0800E762, 0x0800E76E, 0x080977E5u, IW, IW);
    m4aSongNumStart(SE_RETURN);
    gBldRegs.bldCnt = 0xFF;
    TIME(0x0800E770, 0x0800E774, 0x0800E777u, IW);
  }

  TIME(0x0800E776, 0x0800E778, 0x0800E799u);
  sub_800E798();
  TIME(0x0800E77A, 0x0800E780, BACK);
}

/** sub_800E798, 0x0800E798: the mode select drawn: the picked mode's name going by, over and over, and the line of
 *  eight pictures behind it. */
void sub_800E798(void) {
  struct Sprite *s;
  s32 x;
  u32 i;
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qScroll += 0x80;
  TIME(0x0800E798, 0x0800E7C0, select->qScroll <= 200 << 8 ? 0x0800E7C9u : 0x0800E7C3u, IW, IW, IW, IW);
  if (select->qScroll > 200 << 8) {
    TIME(0x0800E7C2, 0x0800E7C6, 0x0800E7C9u, IW);
    select->qScroll -= 200 << 8;
  }

  s = &select->s[0];
  s->y = select->mode * 24 + 64;
  select->s[0].variant = select->mode;
  TIME(0x0800E7C8, 0x0800E7E8, 0x080034CDu, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  x = (select->qScroll >> 8) - 200;
#ifndef MATCHING
  TIME(0x0800E7EA, 0x0800E7FE, 232 - x <= 0 ? 0x0800E817u : 0x0800E801u, IW);
  if (232 - x > 0) TIME(0x0800E800, 0x0800E802, 0x0800E805u);
#endif
  while (232 - x > 0) {
    s->x = 232 - x;
    TIME(0x0800E804, 0x0800E80C, 0x08004159u, IW);
    DisplaySprite(s);
    x += 200;
    TIME(0x0800E80E, 0x0800E814, 232 - x > 0 ? 0x0800E805u : 0x0800E817u);
  }

  s = &select->s[1];
  s->y = select->mode * 24 + 54;
  TIME(0x0800E816, 0x0800E828, 0x0800E82Bu, IW, IW);
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    TIME(0x0800E82A, 0x0800E832, 0x08004159u, IW);
    DisplaySprite(s);
    TIME(0x0800E834, 0x0800E838, i + 1 < 8 ? 0x0800E82Bu : 0x0800E83Bu);
  }
  TIME(0x0800E83A, 0x0800E844, BACK);
}

/** Task_800E868, 0x0800E868: the mode select fading out, then the main menu again or the mode picked. */
void Task_800E868(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qFade += 0x80;
  TIME(0x0800E868, 0x0800E884, select->qFade < 16 << 8 ? 0x0800E921u : 0x0800E887u, IW, IW, IW, IW);
  if (select->qFade >= 16 << 8) {
    select->qFade = 16 << 8;

    TIME(0x0800E886, 0x0800E894, !select->leaving ? 0x0800E8E1u : 0x0800E897u, IW, IW);
    if (select->leaving) {
      gBldRegs.bldCnt = 0;
      gBldRegs.bldY = 0;
      TIME(0x0800E896, 0x0800E8A0, 0x080978B1u, IW, IW);
      m4aSongNumStop(MUS_CHARACTER_SELECTION);
      CLEAR_BACKGROUND_0();
      TIME(0x0800E8A2, 0x0800E8B8, 0x08001621u, IW, IW, IW, IW, IW, IW);
      TaskDestroy(gCurTask);
      TIME(0x0800E8BA, 0x0800E8BE, 0x0800D8FDu);
      CreateMainMenu(1);
      TIME(0x0800E8C0, 0x0800E8C0, 0x0800E92Bu);
    } else {
      gCurTask->main = gUnknown_080B835C[select->mode];
      CLEAR_BACKGROUND_0();
      gMultiSioEnabled = TRUE;
      TIME(0x0800E8E0, 0x0800E908, 0x0800E92Bu, IW, ROM, IW, IW, IW, IW, IW, IW, IW);
    }
  } else {
    gBldRegs.bldY = select->qFade >> 8;
    TIME(0x0800E920, 0x0800E928, 0x0800E799u, IW);
    sub_800E798();
  }
  TIME(0x0800E92A, 0x0800E92E, BACK);
}

/** ModeSelect_InitMultiPak, 0x0800E934: with a Game Pak each, the wait for the others: its pictures, how many players
 *  there are among them, its background, and the link started by the first console. */
void ModeSelect_InitMultiPak(void) {
  struct Background *bg;
  struct Sprite *s;
  s32 i;
  struct ModeSelect *select;
  u8 *vram = (u8 *)OBJ_VRAM0;

  TIME(0x0800E934, 0x0800E944, 0x080977E5u);
  m4aSongNumStart(MUS_VS_PLEASE_WAIT);
  select = TASK_DATA(gCurTask);
  select->seed = gLoadedSaveGame.unk4 + gFrameCount;

  TIME(0x0800E946, 0x0800E968, 0x0800E96Bu, IW, IW, IW, IW, IW);
  for (i = 0; i < MAX_PLAYERS; i++) {
    select->ready[i] = 0;
    select->silent[i] = 0;
    TIME(0x0800E96A, 0x0800E974, i + 1 < MAX_PLAYERS ? 0x0800E96Bu : 0x0800E977u, IW, IW);
  }

  s = &select->s[0];
  s->x = 120;
  s->y = 33;
  s->graphics.dest = vram;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8354[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800E976, 0x0800E9D0, 0x080034CDu, IW, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x540;

  s = &select->s[1];
  s->x = 101;
  s->y = 41;
  s->graphics.dest = vram;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PLEASE_WAIT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800E9D2, 0x0800EA18, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x460;

  s = &select->s[2];
  s->x = 120;
  s->y = 109;
  s->graphics.dest = vram;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PLAYERS_FOUND;
  s->variant = 4;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800EA1A, 0x0800EA5E, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x80;

  s = &select->pressStart;
  s->x = 120;
  s->y = 125;
  s->graphics.dest = vram;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8358[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0800EA60, 0x0800EAAC, 0x080034CDu, IW, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  bg = &select->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TILEMAP_WAIT;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  TIME(0x0800EAAE, 0x0800EADE, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  TIME(0x0800EAE0, 0x0800EAEA, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0800EAF1u : 0x0800EAEDu, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
    TIME(0x0800EAEC, 0x0800EAEE, 0x080070A9u);
    MultiSioStart();
  }

  select->starting = 0;
  select->unk218 = 0;
  gCurTask->main = CODE(Task_MultiPak);
  TIME(0x0800EAF0, 0x0800EB12, BACK, IW, IW, IW, IW);
}

/** Task_MultiPak, 0x0800EB4C: the wait for the others: who is there and who is ready, from each console's packet; the
 *  start, once the first console's says so; a link that failed; B, which goes back; and the pictures, with "press
 *  Start" on the first console once there are two or more, whose Start tells the others. */
void Task_MultiPak(void) {
  s32 numReady;
  s32 numPlayers;
  s32 someoneMissing;
  s32 canStart;
  struct Sprite *s;
  s32 i;
  s32 waiting;
  u8 place;
  u8 connections;
  struct ModeSelect *select;
  union SioPacket *packet;
#ifdef MATCHING
  register s32 word asm("r0");
  register s32 bits asm("r2");
#else
  s32 word;
  s32 bits;
#endif

  numReady = 0;
  numPlayers = 0;
  connections = 0;
  someoneMissing = 0;
  waiting = 0;
  canStart = 1;

  TIME(0x0800EB4C, 0x0800EB76, !(gMultiSioStatusFlags & (SIO_PARENT | 1)) ? 0x0800EBE7u : 0x0800EB79u, IW);
  if (gMultiSioStatusFlags & (SIO_PARENT | 1)) {
    TIME(0x0800EB78, 0x0800EB88, gMultiSioStatusFlags & SIO_RECEIVED(SIO_ID()) ? 0x0800EBD9u : 0x0800EB8Bu,
         0x04000128u);
    if (!(gMultiSioStatusFlags & SIO_RECEIVED(SIO_ID()))) {
      TIME(0x0800EB8A, 0x0800EBA0, gMultiplayerMissingHeartbeats[SIO_ID()] <= MAX_MISSING_HEARTBEATS ? 0x0800EBE7u :
           0x0800EBA3u, 0x04000128u, IW, IW);
      if (gMultiplayerMissingHeartbeats[SIO_ID()]++ > MAX_MISSING_HEARTBEATS) {
        LINK_ERROR();
        return;
      }
    } else {
      TIME(0x0800EBD8, 0x0800EBE4, 0x0800EBE7u, 0x04000128u, IW);
      gMultiplayerMissingHeartbeats[SIO_ID()] = 0;
    }
  }

  select = TASK_DATA(gCurTask);
  select->qFade -= 0x80;
  TIME(0x0800EBE6, 0x0800EC02, select->qFade >= 0 ? 0x0800EC09u : 0x0800EC05u, IW, IW, IW, IW);
  if (select->qFade < 0) {
    TIME(0x0800EC04, 0x0800EC06, 0x0800EC09u, IW);
    select->qFade = 0;
  }
  gBldRegs.bldY = select->qFade >> 8;
  TIME(0x0800EC08, 0x0800EC20, 0x0800EC23u, IW, IW);

  for (i = 0; i < MAX_PLAYERS; i++) {
    packet = &gSioRecv[i];
    word = select->ready[i];
    bits = word << 1;
    select->ready[i] = bits;
    select->silent[i] *= 2;

#ifndef MATCHING
    {
      bool32 heard = (gMultiSioStatusFlags & SIO_RECEIVED(i)) != 0, own = i == SIO_ID();

      TIME(0x0800EC22, 0x0800EC3E, own ? 0x0800EC55u : 0x0800EC41u, IW, IW, IW, IW, 0x04000128u);
      if (!own) TIME(0x0800EC40, 0x0800EC4C, !heard ? 0x0800EC99u : 0x0800EC4Fu, IW);
      if (!own && heard) TIME(0x0800EC4E, 0x0800EC52, packet->menu.kind < PACKET_WAITING ? 0x0800EC99u : 0x0800EC55u,
                              IW);
      if (own || (heard && packet->menu.kind >= PACKET_WAITING)) {
        TIME(0x0800EC54, 0x0800EC70, !someoneMissing ? 0x0800ED01u : 0x0800EC73u, IW);
        if (someoneMissing) TIME(0x0800EC72, 0x0800EC76, 0x0800ED01u);
        TIME(0x0800ED00, 0x0800ED04, 0x0800ED07u, IW);
        TIME(0x0800ED06, 0x0800ED0A, 0x0800ED0Du);
      } else {
        bool32 quiet = !heard && REG_READ16(REG_SIOMULTI0 + i * 2) == 0;

        TIME(0x0800EC98, 0x0800ECB2, heard ? 0x0800ECD5u : 0x0800ECB5u, 0x04000120u + i * 2, IW);
        if (!heard) TIME(0x0800ECB4, 0x0800ECB6, !quiet ? 0x0800ECD5u : 0x0800ECB9u);
        if (quiet) {
          TIME(0x0800ECB8, 0x0800ECC8, select->ready[i] != 0 ? 0x0800ED07u : 0x0800ECCBu, IW, IW, IW);
          if (select->ready[i] == 0) TIME(0x0800ECCA, 0x0800ECCE, 0x0800ED01u);
        } else {
          TIME(0x0800ECD4, 0x0800ECD8, !select->silent[i] ? 0x0800ECE5u : 0x0800ECDBu, IW);
          if (select->silent[i]) TIME(0x0800ECDA, 0x0800ECE2, 0x0800ED01u);
          else TIME(0x0800ECE4, 0x0800ECF0, !heard ? 0x0800ED01u : 0x0800ECF3u, IW);
          if (!select->silent[i] && heard) {
            TIME(0x0800ECF2, 0x0800ECF6, 0x0800ECF9u, IW);
            TIME(0x0800ECF8, 0x0800ECFE, 0x0800ED01u);
          }
        }
        if (!quiet || select->ready[i] == 0) TIME(0x0800ED00, 0x0800ED04, select->ready[i] == 0 ? 0x0800ED0Du :
                                                  0x0800ED07u, IW);
        if (select->ready[i] != 0) TIME(0x0800ED06, 0x0800ED0A, 0x0800ED0Du);
      }
      TIME(0x0800ED0C, 0x0800ED18, i + 1 > 3 ? 0x0800ED1Du : 0x0800ED1Bu);
      if (i + 1 < MAX_PLAYERS) TIME(0x0800ED1A, 0x0800ED1A, 0x0800EC23u);
    }
#endif

    if (i == SIO_ID() || ((gMultiSioStatusFlags & SIO_RECEIVED(i)) && packet->menu.kind >= PACKET_WAITING)) {
      bits |= 1;
      select->ready[i] = bits;
      numReady++;
      connections |= 1 << i;
      if (someoneMissing) {
        waiting = 1;
      }
    } else {
      word = REG_READ16(REG_SIOMULTI0 + i * 2);
      bits = word;
#ifdef MATCHING
      asm("" : : "r"(word));
#endif
      someoneMissing = 1;
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(i)) && bits == 0) {
        waiting = 1;
        select->silent[i] = 1 | select->silent[i];
        if (select->ready[i] == 0) {
          canStart = 0;
        }
      } else if (select->silent[i]) {
        waiting = 1;
        canStart = 0;
      } else if ((gMultiSioStatusFlags & SIO_RECEIVED(i)) && packet->menu.kind < PACKET_WAITING) {
        waiting = 1;
        canStart = 0;
      }
    }

    if (select->ready[i]) {
      numPlayers++;
    }
  }

  TIME(0x0800ED1C, 0x0800ED20, numPlayers != 0 ? 0x0800ED27u : 0x0800ED23u);
  if (numPlayers == 0) {
    TIME(0x0800ED22, 0x0800ED24, 0x0800ED27u);
    numPlayers = 1;
  }

  packet = &gSioRecv[0];
  TIME(0x0800ED26, 0x0800ED32, select->unk218 != 0 ? 0x0800ED7Fu : 0x0800ED35u, IW);
  if (select->unk218 == 0) {
#ifndef MATCHING
    TIME(0x0800ED34, 0x0800ED3E, (gMultiSioStatusFlags & (SIO_PARENT | 1)) != 1 ? 0x0800ED75u : 0x0800ED41u, IW);
    if ((gMultiSioStatusFlags & (SIO_PARENT | 1)) == 1) TIME(0x0800ED40, 0x0800ED44, packet->menu.kind <= PACKET_WAITING
                                                             ? 0x0800ED75u : 0x0800ED47u, IW);
#endif
    if ((gMultiSioStatusFlags & (SIO_PARENT | 1)) == 1 && packet->menu.kind > PACKET_WAITING) {
      LINK_ERROR();
      return;
    }
    TIME(0x0800ED74, 0x0800ED7C, 0x0800ED7Fu, IW);
    select->unk218 = 1;
  }
#ifndef MATCHING

  TIME(0x0800ED7E, 0x0800ED84, waiting ? 0x0800EE59u : 0x0800ED87u, IW);
  if (!waiting) TIME(0x0800ED86, 0x0800ED88, packet->menu.kind != PACKET_STARTING ? 0x0800EE59u : 0x0800ED8Bu);
  if (!waiting && packet->menu.kind == PACKET_STARTING) TIME(0x0800ED8A, 0x0800ED94, !select->unk218 ? 0x0800EE59u :
                                                             0x0800ED97u, IW);
#endif

  if (!waiting && packet->menu.kind == PACKET_STARTING && select->unk218) {
    place = 2;
    gUnknown_03005010 = packet->menu.unk10;
    gMultiplayerConnections = packet->menu.value;
    TIME(0x0800ED96, 0x0800EDAC, 0x0800EDAFu, IW, IW, IW, IW);
    for (i = MAX_PLAYERS - 1; i >= 0; i--) {
      packet = &gSioRecv[i];
#ifndef MATCHING
      TIME(0x0800EDAE, 0x0800EDBC, i != SIO_ID() ? 0x0800EDDDu : 0x0800EDBFu, 0x04000128u);
      if (i != SIO_ID()) TIME(0x0800EDDC, 0x0800EDE8, !(gMultiSioStatusFlags & SIO_RECEIVED(i)) ? 0x0800EE09u :
                              0x0800EDEBu, IW);
#endif
      if (i == SIO_ID()) {
        TIME(0x0800EDBE, 0x0800EDC4, 0x0800EE15u, IW, IW);
        gUnknown_03005008[i] |= 0xFF;
      } else if (gMultiSioStatusFlags & SIO_RECEIVED(i)) {
        TIME(0x0800EDEA, 0x0800EDF2, 0x0800FD6Du);
        sub_800FD9C(&packet->id);
        TIME(0x0800EDF4, 0x0800EE02, 0x0800EE15u, IW);
        gUnknown_03005008[i] = place--;
      } else {
        TIME(0x0800EE08, 0x0800EE12, 0x0800EE15u, IW, IW);
        gUnknown_03005008[i] |= 0xFF;
        place--;
      }
      TIME(0x0800EE14, 0x0800EE1C, i - 1 >= 0 ? 0x0800EDAFu : 0x0800EE1Fu);
    }

    select->unk200 = 0;
    select->starting = 0;
    gMultiplayerMissingHeartbeats[3] = 0;
    gMultiplayerMissingHeartbeats[2] = 0;
    gMultiplayerMissingHeartbeats[1] = 0;
    gMultiplayerMissingHeartbeats[0] = 0;
    gCurTask->main = CODE(Task_800F058);
    TIME(0x0800EE1E, 0x0800EE44, 0x08099845u, IW, IW, IW, IW, IW, IW, IW, IW);
    TIME(0x08099844, 0x08099844, (u32)gCurTask->main);
    CALL(gCurTask->main)();
    TIME(0x0800EE46, 0x0800EE46, 0x0800F027u);
    TIME(0x0800F026, 0x0800F034, BACK);
    return;
  } else if (packet->menu.kind > PACKET_STARTED) {
    LINK_ERROR();
    return;
  } else if (gPressedKeys & B_BUTTON) {
    TIME(0x0800EE58, 0x0800EE5E, 0x0800EE9Du);
    TIME(0x0800EE9C, 0x0800EEA6, 0x0800EEA9u, IW);
    gMultiSioEnabled = FALSE;
    TIME(0x0800EEA8, 0x0800EEB0, 0x080070C1u, IW);
    MultiSioStop();
    TIME(0x0800EEB2, 0x0800EEB6, 0x08006C61u);
    MultiSioInit(0);
    packet = &gSioSend;
    packet->menu.kind = 0;
    TIME(0x0800EEB8, 0x0800EEC4, 0x080978B1u, IW);
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    TIME(0x0800EEC6, 0x0800EECA, 0x080977E5u);
    m4aSongNumStart(SE_RETURN);
    CLEAR_BACKGROUND_0();
    TIME(0x0800EECC, 0x0800EEE4, 0x08001621u, IW, IW, IW, IW, IW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0800EEE6, 0x0800EEE8, 0x0800E471u);
    CreateMultiplayerModeSelectScreen();
    TIME(0x0800EEEA, 0x0800EEEA, 0x0800F027u);
    TIME(0x0800F026, 0x0800F034, BACK);
    return;
  }

  select->s[2].variant = numPlayers + 3;
  TIME(0x0800EE58, 0x0800EE5E, 0x0800EE9Du);
  TIME(0x0800EE9C, 0x0800EEA6, 0x0800EF05u, IW);
  TIME(0x0800EF04, 0x0800EF12, 0x0800EF15u, IW);
  for (i = 0; i < 3; i++) {
    s = &select->s[i];
    TIME(0x0800EF14, 0x0800EF18, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x0800EF1A, 0x0800EF1E, 0x08004159u);
    DisplaySprite(s);
    TIME(0x0800EF20, 0x0800EF26, i + 1 < 3 ? 0x0800EF15u : 0x0800EF29u);
  }

  TIME(0x0800EF28, 0x0800EF32, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0800EFEDu : 0x0800EF35u, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
#ifndef MATCHING
    TIME(0x0800EF34, 0x0800EF38, numPlayers <= 1 ? 0x0800EF51u : 0x0800EF3Bu);
    if (numPlayers > 1) TIME(0x0800EF3A, 0x0800EF3E, !canStart ? 0x0800EF51u : 0x0800EF41u);
#endif
    if (numPlayers > 1 && canStart) {
      s = &select->pressStart;
      TIME(0x0800EF40, 0x0800EF48, 0x080034CDu);
      UpdateSpriteAnimation(s);
      TIME(0x0800EF4A, 0x0800EF4E, 0x08004159u);
      DisplaySprite(s);
    }

    TIME(0x0800EF50, 0x0800EF5A, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0800EFEDu : 0x0800EF5Du, IW);
    if (gMultiSioStatusFlags & SIO_PARENT) {
#ifndef MATCHING
      bool32 pressed = !waiting && numReady > 1 && (gPressedKeys & START_BUTTON);

      TIME(0x0800EF5C, 0x0800EF60, waiting ? 0x0800EF75u : 0x0800EF63u);
      if (!waiting) TIME(0x0800EF62, 0x0800EF66, numReady <= 1 ? 0x0800EF75u : 0x0800EF69u);
      if (!waiting && numReady > 1) TIME(0x0800EF68, 0x0800EF72, pressed ? 0x0800EF8Bu : 0x0800EF75u, IW);
      if (!pressed) TIME(0x0800EF74, 0x0800EF7C, !select->starting ? 0x0800EFFBu : 0x0800EF7Fu, IW);
      if (!pressed && select->starting) TIME(0x0800EF7E, 0x0800EF82, waiting ? 0x0800EFEDu : 0x0800EF85u);
      if (!pressed && select->starting && !waiting) TIME(0x0800EF84, 0x0800EF88, numReady <= 1 ? 0x0800EFEDu :
                                                         0x0800EF8Bu);
#endif
      if ((!waiting && numReady > 1 && (gPressedKeys & START_BUTTON)) || (select->starting && !waiting && numReady > 1)) {
        packet = &gSioSend;
        packet->id.kind = PACKET_STARTING;
        packet->id.value = connections;
        packet->id.playerId = gLoadedSaveGame.unk4;
        DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
        packet->id.playerId = gLoadedSaveGame.unk4;
        packet->id.unk10 = select->seed;
        DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
        select->starting = 1;
        TIME(0x0800EF8A, 0x0800EFCC, 0x0800F027u, IW, IW, IW, IW, DMA3, IW, IW, IW, IW, DMA3, IW);
        TIME(0x0800F026, 0x0800F034, BACK);
        return;
      }
    }
  }
#ifndef MATCHING
  if (!(gMultiSioStatusFlags & SIO_PARENT) || select->starting) TIME(0x0800EFEC, 0x0800EFF4, !select->starting ?
                                                                     0x0800EFFBu : 0x0800EFF7u, IW);
#endif

  if (select->starting) {
    TIME(0x0800EFF6, 0x0800EFF8, 0x0800EFFBu, IW);
    select->starting = 0;
  }

  packet = &gSioSend;
  packet->id.kind = PACKET_WAITING;
  packet->id.playerId = gLoadedSaveGame.unk4;
  DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
  packet->id.playerId = gLoadedSaveGame.unk4;
  DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
  TIME(0x0800EFFA, 0x0800F024, 0x0800F027u, IW, IW, IW, DMA3, IW, IW, DMA3);
  TIME(0x0800F026, 0x0800F034, BACK);
}

// Which consoles are linked, as the last step of the start reads it. For the console's compiler it goes through a pointer,
// set where it changes nothing but the registers the compiler picks.
#ifdef MATCHING
#define LINKED_CONSOLES (*linked)
#else
#define LINKED_CONSOLES gMultiplayerConnections
#endif

/** 0x0800F04C, Task_800F058: the start: a console silent for too long ends the link, the first one's word that all have
 *  answered opens the screen that says so, and until then each says it heard; B on the first console, or its word that
 *  it waits again, goes back to the mode select. */
void Task_800F058(void) {
  struct Sprite *s;
  s32 i;
  s32 numPlayers;
  u32 id;
  u8 connections;
  union SioPacket *recv;
  union SioPacket *send;
  struct ModeSelect *select;
#ifdef MATCHING
  u8 *linked;
#endif

  numPlayers = 0;
  connections = 0;
  select = TASK_DATA(gCurTask);

#ifndef MATCHING
  TIME(0x0800F04C, 0x0800F072, gGameMode <= 1 ? 0x0800F10Du : 0x0800F075u, IW, IW, IW);
  if (gGameMode > 1) TIME_LINK(0x0800F074, 0x0800F0F4, 0x0800F10A, 0x0800F10C);
#endif
  if (IS_MULTI_PLAYER) {
    for (id = 0; id < MAX_PLAYERS && ((gMultiplayerConnections >> id) & 1); id++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSING_HEARTBEATS) {
          LINK_ERROR();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }
  }

  recv = &gSioRecv[0];
  TIME(0x0800F10C, 0x0800F114, recv->menu.kind != PACKET_STARTED ? 0x0800F131u : 0x0800F117u, IW);
  if (recv->menu.kind == PACKET_STARTED) {
    gGameMode = GAME_MODE_RACE;
    TIME(0x0800F116, 0x0800F122, 0x08001621u, IW, IW);
    TaskDestroy(gCurTask);
#ifdef MATCHING
    asm("" : : "r"(select));
#endif
    TIME(0x0800F124, 0x0800F128, 0x0803C17Du);
    CreateMultipackOutcomeScreen(0);
    TIME(0x0800F12A, 0x0800F12A, 0x0800F2CBu);
    TIME(0x0800F2CA, 0x0800F2D6, BACK);
    return;
  }

#ifndef MATCHING
  TIME(0x0800F130, 0x0800F132, recv->menu.kind == PACKET_WAITING ? 0x0800F14Du : 0x0800F135u);
  if (recv->menu.kind != PACKET_WAITING) TIME(0x0800F134, 0x0800F13E, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0800F1ADu
                                              : 0x0800F141u, IW);
  if (recv->menu.kind != PACKET_WAITING && (gMultiSioStatusFlags & SIO_PARENT)) TIME(0x0800F140, 0x0800F14A,
                                                                                     !(gPressedKeys & B_BUTTON) ?
                                                                                     0x0800F1ADu : 0x0800F14Du, IW);

#endif
  if (recv->menu.kind == PACKET_WAITING || ((gMultiSioStatusFlags & SIO_PARENT) && (gPressedKeys & B_BUTTON))) {
    gMultiSioEnabled = FALSE;
    TIME(0x0800F14C, 0x0800F154, 0x080070C1u, IW);
    MultiSioStop();
    TIME(0x0800F156, 0x0800F15A, 0x08006C61u);
    MultiSioInit(0);
    recv = &gSioSend;
    recv->menu.kind = 0;
    TIME(0x0800F15C, 0x0800F168, 0x080978B1u, IW);
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    TIME(0x0800F16A, 0x0800F16E, 0x080977E5u);
    m4aSongNumStart(SE_RETURN);
    CLEAR_BACKGROUND_0();
    TIME(0x0800F170, 0x0800F188, 0x08001621u, IW, IW, IW, IW, IW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0800F18A, 0x0800F18C, 0x0800E471u);
    CreateMultiplayerModeSelectScreen();
    TIME(0x0800F18E, 0x0800F18E, 0x0800F2CBu);
    TIME(0x0800F2CA, 0x0800F2D6, BACK);
    return;
  }

  TIME(0x0800F1AC, 0x0800F1B6, 0x0800F1B9u);
  for (i = 0; i < MAX_PLAYERS; i++) {
    recv = &gSioRecv[i];
    select->ready[i] *= 2;
#ifndef MATCHING
    TIME(0x0800F1B8, 0x0800F1CC, SIO_ID() == i ? 0x0800F1D5u : 0x0800F1CFu, IW, IW, 0x04000128u);
    if (SIO_ID() != i) TIME(0x0800F1CE, 0x0800F1D2, recv->menu.kind <= PACKET_WAITING ? 0x0800F1DFu : 0x0800F1D5u, IW);
#endif
    if (SIO_ID() == i || recv->menu.kind > PACKET_WAITING) {
      TIME(0x0800F1D4, 0x0800F1DC, 0x0800F1DFu);
      connections |= 1 << i;
    }
    TIME(0x0800F1DE, 0x0800F1E2, !select->ready[i] ? 0x0800F1E7u : 0x0800F1E5u, IW);
    if (select->ready[i]) {
      TIME(0x0800F1E4, 0x0800F1E4, 0x0800F1E7u);
      numPlayers++;
    }
    TIME(0x0800F1E6, 0x0800F1EE, i + 1 < MAX_PLAYERS ? 0x0800F1B9u : 0x0800F1F1u);
  }

  TIME(0x0800F1F0, 0x0800F1F2, numPlayers != 0 ? 0x0800F1F7u : 0x0800F1F5u);
  if (numPlayers == 0) {
    TIME(0x0800F1F4, 0x0800F1F4, 0x0800F1F7u);
    numPlayers = 1;
#ifdef MATCHING
    linked = &gMultiplayerConnections;
#endif
  }

  select->s[2].variant = numPlayers + 3;
  TIME(0x0800F1F6, 0x0800F1FE, 0x0800F201u, IW);
  for (i = 0; i < 3; i++) {
    s = &select->s[i];
    TIME(0x0800F200, 0x0800F204, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x0800F206, 0x0800F20A, 0x08004159u);
    DisplaySprite(s);
    TIME(0x0800F20C, 0x0800F212, i + 1 < 3 ? 0x0800F201u : 0x0800F215u);
  }

  TIME(0x0800F214, 0x0800F21E, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0800F2ABu : 0x0800F221u, IW);
  if (gMultiSioStatusFlags & SIO_PARENT) {
    send = &gSioSend;
    send->id.kind = PACKET_STARTED;
    send->id.value = connections;
    send->id.playerId = gLoadedSaveGame.unk4;
    DMA3_COPY32(gLoadedSaveGame.playerName, send->id.name, sizeof(gLoadedSaveGame.playerName));

    TIME(0x0800F220, 0x0800F24E, 0x0800F251u, IW, IW, IW, IW, DMA3, IW);
    for (i = 0, connections = LINKED_CONSOLES; i < MAX_PLAYERS; i++) {
#ifndef MATCHING
      TIME(0x0800F250, 0x0800F258, !((connections >> i) & 1) ? 0x0800F277u : 0x0800F25Bu);
      if ((connections >> i) & 1) TIME(0x0800F25A, 0x0800F25C, i == 0 ? 0x0800F277u : 0x0800F25Fu);
#endif
      if (((connections >> i) & 1) && i != 0) {
        TIME(0x0800F25E, 0x0800F26A, !(gMultiSioStatusFlags & SIO_RECEIVED(i)) ? 0x0800F2A5u : 0x0800F26Du, IW);
        if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) goto notYet;
        recv = &gSioRecv[i];
        TIME(0x0800F26C, 0x0800F274, recv->menu.kind != PACKET_STARTING ? 0x0800F2A5u : 0x0800F277u, IW);
        if (recv->menu.kind != PACKET_STARTING) goto notYet;
      }
      TIME(0x0800F276, 0x0800F27C, i + 1 < MAX_PLAYERS ? 0x0800F251u : 0x0800F27Fu);
    }
    TIME(0x0800F27E, 0x0800F27E, 0x0800F2CBu);
    TIME(0x0800F2CA, 0x0800F2D6, BACK);
    return;

  notYet:
    send->id.kind = PACKET_STARTING;
    TIME(0x0800F2A4, 0x0800F2A8, 0x0800F2CBu, IW);
  } else {
    send = &gSioSend;
    send->id.kind = PACKET_STARTING;
    send->id.value = connections;
    send->id.playerId = gLoadedSaveGame.unk4;
    DMA3_COPY32(gLoadedSaveGame.playerName, send->id.name, sizeof(gLoadedSaveGame.playerName));
    TIME(0x0800F2AA, 0x0800F2C8, 0x0800F2CBu, IW, IW, IW, IW, DMA3);
  }
  TIME(0x0800F2CA, 0x0800F2D6, BACK);
}

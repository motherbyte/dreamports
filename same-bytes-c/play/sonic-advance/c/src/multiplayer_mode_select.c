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

  if (gLoadedSaveGame.unk4 == 0) {
    m4aSongNumStartOrChange(MUS_CHARACTER_SELECTION);
    gGameMode = GAME_MODE_RACE;
    CreatePlayerNameInputMenu();
    return;
  }

  gDispCnt = 0x1141;
  gBgCntRegs[0] = 0x1E03;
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
  DrawBackground(bg);

  m4aSongNumStartOrChange(MUS_CHARACTER_SELECTION);
}

/** Task_800E648, 0x0800E648: the mode select, taking keys: up and down change the mode, A picks it, with the link's
 *  packets emptied, and B goes back, with the link stopped. */
void Task_800E648(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  if (gRepeatedKeys & DPAD_UP) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    if (--select->mode >= NUM_PAK_MODES) {
      select->mode = PAK_MODE_SINGLE;
    }
    select->qScroll = 0;
  } else if (gRepeatedKeys & DPAD_DOWN) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    if (++select->mode >= NUM_PAK_MODES) {
      select->mode = PAK_MODE_MULTI;
    }
    select->qScroll = 0;
  }

  if (gPressedKeys & A_BUTTON) {
    select->leaving = 0;
    m4aSongNumStart(SE_SELECT);
    DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
    DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
    gBldRegs.bldCnt = 0xFF;
    gCurTask->main = CODE(Task_800E868);
  } else if (gPressedKeys & B_BUTTON) {
    s32 leaving = 1;
    select->leaving = leaving;
    gMultiSioEnabled = FALSE;
    MultiSioStop();
    MultiSioInit(0);
    gCurTask->main = CODE(Task_800E868);
    m4aSongNumStart(SE_RETURN);
    gBldRegs.bldCnt = 0xFF;
  }

  sub_800E798();
}

/** sub_800E798, 0x0800E798: the mode select drawn: the picked mode's name going by, over and over, and the line of
 *  eight pictures behind it. */
void sub_800E798(void) {
  struct Sprite *s;
  s32 x;
  u32 i;
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qScroll += 0x80;
  if (select->qScroll > 200 << 8) {
    select->qScroll -= 200 << 8;
  }

  s = &select->s[0];
  s->y = select->mode * 24 + 64;
  select->s[0].variant = select->mode;
  UpdateSpriteAnimation(s);

  x = (select->qScroll >> 8) - 200;
  while (232 - x > 0) {
    s->x = 232 - x;
    DisplaySprite(s);
    x += 200;
  }

  s = &select->s[1];
  s->y = select->mode * 24 + 54;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }
}

/** Task_800E868, 0x0800E868: the mode select fading out, then the main menu again or the mode picked. */
void Task_800E868(void) {
  struct ModeSelect *select = TASK_DATA(gCurTask);

  select->qFade += 0x80;
  if (select->qFade >= 16 << 8) {
    select->qFade = 16 << 8;

    if (select->leaving) {
      gBldRegs.bldCnt = 0;
      gBldRegs.bldY = 0;
      m4aSongNumStop(MUS_CHARACTER_SELECTION);
      CLEAR_BACKGROUND_0();
      TaskDestroy(gCurTask);
      CreateMainMenu(1);
    } else {
      gCurTask->main = gUnknown_080B835C[select->mode];
      CLEAR_BACKGROUND_0();
      gMultiSioEnabled = TRUE;
    }
  } else {
    gBldRegs.bldY = select->qFade >> 8;
    sub_800E798();
  }
}

/** ModeSelect_InitMultiPak, 0x0800E934: with a Game Pak each, the wait for the others: its pictures, how many players
 *  there are among them, its background, and the link started by the first console. */
void ModeSelect_InitMultiPak(void) {
  struct Background *bg;
  struct Sprite *s;
  s32 i;
  struct ModeSelect *select;
  u8 *vram = (u8 *)OBJ_VRAM0;

  m4aSongNumStart(MUS_VS_PLEASE_WAIT);
  select = TASK_DATA(gCurTask);
  select->seed = gLoadedSaveGame.unk4 + gFrameCount;

  for (i = 0; i < MAX_PLAYERS; i++) {
    select->ready[i] = 0;
    select->silent[i] = 0;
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
  DrawBackground(bg);

  if (gMultiSioStatusFlags & SIO_PARENT) {
    MultiSioStart();
  }

  select->starting = 0;
  select->unk218 = 0;
  gCurTask->main = CODE(Task_MultiPak);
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

  if (gMultiSioStatusFlags & (SIO_PARENT | 1)) {
    if (!(gMultiSioStatusFlags & SIO_RECEIVED(SIO_ID()))) {
      if (gMultiplayerMissingHeartbeats[SIO_ID()]++ > MAX_MISSING_HEARTBEATS) {
        LINK_ERROR();
        return;
      }
    } else {
      gMultiplayerMissingHeartbeats[SIO_ID()] = 0;
    }
  }

  select = TASK_DATA(gCurTask);
  select->qFade -= 0x80;
  if (select->qFade < 0) {
    select->qFade = 0;
  }
  gBldRegs.bldY = select->qFade >> 8;

  for (i = 0; i < MAX_PLAYERS; i++) {
    packet = &gSioRecv[i];
    word = select->ready[i];
    bits = word << 1;
    select->ready[i] = bits;
    select->silent[i] *= 2;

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

  if (numPlayers == 0) {
    numPlayers = 1;
  }

  packet = &gSioRecv[0];
  if (select->unk218 == 0) {
    if ((gMultiSioStatusFlags & (SIO_PARENT | 1)) == 1 && packet->menu.kind > PACKET_WAITING) {
      LINK_ERROR();
      return;
    }
    select->unk218 = 1;
  }

  if (!waiting && packet->menu.kind == PACKET_STARTING && select->unk218) {
    place = 2;
    gUnknown_03005010 = packet->menu.unk10;
    gMultiplayerConnections = packet->menu.value;
    for (i = MAX_PLAYERS - 1; i >= 0; i--) {
      packet = &gSioRecv[i];
      if (i == SIO_ID()) {
        gUnknown_03005008[i] |= 0xFF;
      } else if (gMultiSioStatusFlags & SIO_RECEIVED(i)) {
        sub_800FD9C(&packet->id);
        gUnknown_03005008[i] = place--;
      } else {
        gUnknown_03005008[i] |= 0xFF;
        place--;
      }
    }

    select->unk200 = 0;
    select->starting = 0;
    gMultiplayerMissingHeartbeats[3] = 0;
    gMultiplayerMissingHeartbeats[2] = 0;
    gMultiplayerMissingHeartbeats[1] = 0;
    gMultiplayerMissingHeartbeats[0] = 0;
    gCurTask->main = CODE(Task_800F058);
    CALL(gCurTask->main)();
    return;
  } else if (packet->menu.kind > PACKET_STARTED) {
    LINK_ERROR();
    return;
  } else if (gPressedKeys & B_BUTTON) {
    gMultiSioEnabled = FALSE;
    MultiSioStop();
    MultiSioInit(0);
    packet = &gSioSend;
    packet->menu.kind = 0;
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    m4aSongNumStart(SE_RETURN);
    CLEAR_BACKGROUND_0();
    TaskDestroy(gCurTask);
    CreateMultiplayerModeSelectScreen();
    return;
  }

  select->s[2].variant = numPlayers + 3;
  for (i = 0; i < 3; i++) {
    s = &select->s[i];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    if (numPlayers > 1 && canStart) {
      s = &select->pressStart;
      UpdateSpriteAnimation(s);
      DisplaySprite(s);
    }

    if (gMultiSioStatusFlags & SIO_PARENT) {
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
        return;
      }
    }
  }

  if (select->starting) {
    select->starting = 0;
  }

  packet = &gSioSend;
  packet->id.kind = PACKET_WAITING;
  packet->id.playerId = gLoadedSaveGame.unk4;
  DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
  packet->id.playerId = gLoadedSaveGame.unk4;
  DMA3_COPY32(gLoadedSaveGame.playerName, packet->id.name, sizeof(gLoadedSaveGame.playerName));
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
  if (recv->menu.kind == PACKET_STARTED) {
    gGameMode = GAME_MODE_RACE;
    TaskDestroy(gCurTask);
#ifdef MATCHING
    asm("" : : "r"(select));
#endif
    CreateMultipackOutcomeScreen(0);
    return;
  }

  if (recv->menu.kind == PACKET_WAITING || ((gMultiSioStatusFlags & SIO_PARENT) && (gPressedKeys & B_BUTTON))) {
    gMultiSioEnabled = FALSE;
    MultiSioStop();
    MultiSioInit(0);
    recv = &gSioSend;
    recv->menu.kind = 0;
    m4aSongNumStop(MUS_CHARACTER_SELECTION);
    m4aSongNumStart(SE_RETURN);
    CLEAR_BACKGROUND_0();
    TaskDestroy(gCurTask);
    CreateMultiplayerModeSelectScreen();
    return;
  }

  for (i = 0; i < MAX_PLAYERS; i++) {
    recv = &gSioRecv[i];
    select->ready[i] *= 2;
    if (SIO_ID() == i || recv->menu.kind > PACKET_WAITING) {
      connections |= 1 << i;
    }
    if (select->ready[i]) {
      numPlayers++;
    }
  }

  if (numPlayers == 0) {
    numPlayers = 1;
#ifdef MATCHING
    linked = &gMultiplayerConnections;
#endif
  }

  select->s[2].variant = numPlayers + 3;
  for (i = 0; i < 3; i++) {
    s = &select->s[i];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    send = &gSioSend;
    send->id.kind = PACKET_STARTED;
    send->id.value = connections;
    send->id.playerId = gLoadedSaveGame.unk4;
    DMA3_COPY32(gLoadedSaveGame.playerName, send->id.name, sizeof(gLoadedSaveGame.playerName));

    for (i = 0, connections = LINKED_CONSOLES; i < MAX_PLAYERS; i++) {
      if (((connections >> i) & 1) && i != 0) {
        if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) goto notYet;
        recv = &gSioRecv[i];
        if (recv->menu.kind != PACKET_STARTING) goto notYet;
      }
    }
    return;

  notYet:
    send->id.kind = PACKET_STARTING;
  } else {
    send = &gSioSend;
    send->id.kind = PACKET_STARTING;
    send->id.value = connections;
    send->id.playerId = gLoadedSaveGame.unk4;
    DMA3_COPY32(gLoadedSaveGame.playerName, send->id.name, sizeof(gLoadedSaveGame.playerName));
  }
}

// The screen that says whether the link between the consoles worked, then opens the players' results or the main menu.
#include "background.h"
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "time.h"

void MultiSioStop(void);
void CreateMainMenu(u32 param0);
void CreateMultiplayerResultsScreen(u8 mode);

void Task_MultipackOutcomeScreen(void);

#define ANIM_OUTCOME_MESSAGES 889
#define ANIM_BLACK_RECT 860
#define OUTCOME_CONNECTION_SUCCESS 0

/** The screen's task: its background and pictures, how far the message has moved, how many frames are left, the outcome
 *  and how many players there are. */
struct CommunicationOutcomeScreen {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Sprite message;
  /* 0x070 */ struct Sprite band;
  /* 0x0A0 */ struct Sprite character;
  /* 0x0D0 */ u8 fillerD0[0x12C];
  /* 0x1FC */ s32 qScroll;
  /* 0x200 */ u16 framesLeft;
  /* 0x202 */ u8 filler202;
  /* 0x203 */ u8 outcome;
  /* 0x204 */ u8 filler204[2];
  /* 0x206 */ u8 numPlayers;
  /* 0x207 */ u8 filler207[0x15];
};

/** For each outcome: how long its message is, its picture and which of its kind, its tile map and its sound. */
extern const u8 gUnknown_084A6908[2];
extern const u16 gUnknown_084A690A[2];
extern const u8 gUnknown_084A690E[2];
extern const u16 gUnknown_084A691A[2];
extern const u16 gUnknown_084A691E[2];
/** Where the first of the players' pictures goes, for each number of them. */
extern const u16 gUnknown_084A6910[5];

/** CreateMultipackOutcomeScreen, 0x0803C17C: the outcome's screen, sound and task, black at first. */
void CreateMultipackOutcomeScreen(u8 outcome) {
  u8 i;
  u8 count;
  struct Task *t;
  struct CommunicationOutcomeScreen *screen;
  struct Sprite *s;
  struct Background *bg;

  gDispCnt = 0x3140;
  gBgCntRegs[0] = 0x803;
  gBgScrollRegs[0][0] = 0x100;
  gBgScrollRegs[0][1] = 0;
  gWinRegs[0] = 240;
  gWinRegs[2] = 160;
  gWinRegs[4] = 0x31;
  gWinRegs[5] = 0x31;
  gBldRegs.bldCnt = 0xBF;
  gBldRegs.bldY = 16;

  TIME(0x0803C17C, 0x0803C1D2, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_MultipackOutcomeScreen), sizeof(struct CommunicationOutcomeScreen), 0x2000, 0, NULL);
  screen = TASK_DATA(t);
  screen->outcome = outcome;
  screen->framesLeft = 120;
  screen->qScroll = 0;

  TIME(0x0803C1D4, 0x0803C1F8, 0x0803C1FBu, IW, IW, IW, IW, IW);
  for (i = 0, count = 0; i < MAX_PLAYERS; i++) {
    TIME(0x0803C1FA, 0x0803C202, !((gMultiplayerConnections >> i) & 1) ? 0x0803C20Bu : 0x0803C205u);
    if ((gMultiplayerConnections >> i) & 1) {
      TIME(0x0803C204, 0x0803C208, 0x0803C20Bu);
      count++;
    }
    TIME(0x0803C20A, 0x0803C212, i + 1 < MAX_PLAYERS ? 0x0803C1FBu : 0x0803C215u);
  }
  screen->numPlayers = count;

  s = &screen->character;
  s->x = 93;
  s->y = 85;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x300);
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_084A690A[outcome];
  s->variant = gUnknown_084A690E[outcome];
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0803C214, 0x0803C278, 0x080034CDu, IW, IW, IW, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->message;
  s->x = 0;
  s->y = 32;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_OUTCOME_MESSAGES;
  s->variant = screen->outcome + 8;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0803C27A, 0x0803C2BE, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->band;
  s->x = 0;
  s->y = 21;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x180);
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BLACK_RECT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x0803C2C0, 0x0803C302, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  bg = &screen->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0x4000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  bg->tilemapId = gUnknown_084A691A[outcome];
  TIME(0x0803C304, 0x0803C33A, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW);
  DrawBackground(bg);

  TIME(0x0803C33C, 0x0803C346, 0x080977E5u, ROM);
  m4aSongNumStart(gUnknown_084A691E[outcome]);
  TIME(0x0803C348, 0x0803C356, BACK);
}

/** Task_MultipackOutcomeScreen, 0x0803C3B0: the outcome shown, with a picture for each player when the link worked and
 *  the message going by, for two seconds; then it fades out and opens the players' results, or stops the link and opens
 *  the main menu. */
void Task_MultipackOutcomeScreen(void) {
  struct Sprite *s;
  struct CommunicationOutcomeScreen *screen = TASK_DATA(gCurTask);
  u32 i;

  s = &screen->character;
  TIME(0x0803C3B0, 0x0803C3D2, 0x080034CDu, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x0803C3D4, 0x0803C3DC, screen->outcome != OUTCOME_CONNECTION_SUCCESS ? 0x0803C429u : 0x0803C3DFu, IW);
  if (screen->outcome == OUTCOME_CONNECTION_SUCCESS) {
    u32 left = screen->numPlayers;
    s->x = gUnknown_084A6910[screen->numPlayers];
    TIME(0x0803C3DE, 0x0803C3FA, left == 0 ? 0x0803C439u : 0x0803C3FDu, IW, ROM, IW);
    while (left != 0) {
      TIME(0x0803C3FC, 0x0803C400, 0x08004159u);
      DisplaySprite(s);
      s->x += 42;
      left--;
      TIME(0x0803C402, 0x0803C40C, left != 0 ? 0x0803C3FDu : 0x0803C40Fu, IW, IW);
    }
#ifndef MATCHING
    if (screen->numPlayers != 0) TIME(0x0803C40E, 0x0803C40E, 0x0803C439u);
#endif
  } else {
    TIME(0x0803C428, 0x0803C42C, 0x08004159u);
    DisplaySprite(s);
    TIME(0x0803C42E, 0x0803C436, 0x0803C439u);
  }

  {
    s32 width = gUnknown_084A6908[screen->outcome];
    s32 x;

    screen->qScroll += 0x80;
    TIME(0x0803C438, 0x0803C454, screen->qScroll <= width << 8 ? 0x0803C45Bu : 0x0803C457u, IW, ROM, IW, IW);
    if (screen->qScroll > width << 8) {
      TIME(0x0803C456, 0x0803C458, 0x0803C45Bu, IW);
      screen->qScroll -= width << 8;
    }

    s = &screen->message;
    TIME(0x0803C45A, 0x0803C460, 0x080034CDu);
    UpdateSpriteAnimation(s);
    x = (screen->qScroll >> 8) - width;
#ifndef MATCHING
    TIME(0x0803C462, 0x0803C472, 251 - x <= -11 ? 0x0803C495u : 0x0803C475u, IW);
    if (251 - x > -11) TIME(0x0803C474, 0x0803C47C, 0x0803C47Fu);
#endif
    while (251 - x > -11) {
      s->x = 251 - x;
      TIME(0x0803C47E, 0x0803C488, 0x08004159u, IW);
      DisplaySprite(s);
      x += width;
      TIME(0x0803C48A, 0x0803C492, 251 - x > -11 ? 0x0803C47Fu : 0x0803C495u);
    }

    s = &screen->band;
    s->y = 21;
    TIME(0x0803C494, 0x0803C49A, 0x0803C49Du, IW);
    for (i = 0; i < 8; i++) {
      s->x = i * 32;
      TIME(0x0803C49C, 0x0803C4A4, 0x08004159u, IW);
      DisplaySprite(s);
      TIME(0x0803C4A6, 0x0803C4AA, i + 1 < 8 ? 0x0803C49Du : 0x0803C4ADu);
    }
  }

  TIME(0x0803C4AC, 0x0803C4B8, screen->framesLeft == 0 ? 0x0803C4E1u : 0x0803C4BBu, IW);
  if (screen->framesLeft != 0) {
    screen->framesLeft--;
    TIME(0x0803C4BA, 0x0803C4C4, gBldRegs.bldY == 0 ? 0x0803C55Bu : 0x0803C4C7u, IW, IW);
    if (gBldRegs.bldY != 0) {
      TIME(0x0803C4C6, 0x0803C4CA, 0x0803C55Bu, IW);
      gBldRegs.bldY--;
    }
    TIME(0x0803C55A, 0x0803C568, BACK);
    return;
  }

  TIME(0x0803C4E0, 0x0803C4E6, gBldRegs.bldY == 16 ? 0x0803C4F5u : 0x0803C4E9u, IW);
  if (gBldRegs.bldY != 16) {
    TIME(0x0803C4E8, 0x0803C4EC, 0x0803C55Bu, IW);
    gBldRegs.bldY++;
  } else {
    u8 outcome = screen->outcome;
    TIME(0x0803C4F4, 0x0803C500, 0x08001955u, IW);
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    TIME(0x0803C502, 0x0803C518, outcome != OUTCOME_CONNECTION_SUCCESS ? 0x0803C541u : 0x0803C51Bu, IW, IW, IW, IW, IW);
    if (outcome == OUTCOME_CONNECTION_SUCCESS) {
      TIME(0x0803C51A, 0x0803C51E, 0x0803A921u);
      CreateMultiplayerResultsScreen(0);
      TIME(0x0803C520, 0x0803C520, 0x0803C55Bu);
    } else {
      gMultiSioEnabled = FALSE;
      TIME(0x0803C540, 0x0803C546, 0x080070C1u, IW);
      MultiSioStop();
      TIME(0x0803C548, 0x0803C54C, 0x08006C61u);
      MultiSioInit(0);
      gTilemapsRef = gTilemaps;
      TIME(0x0803C54E, 0x0803C558, 0x0800D8FDu, IW);
      CreateMainMenu(1);
    }
  }
  TIME(0x0803C55A, 0x0803C568, BACK);
}

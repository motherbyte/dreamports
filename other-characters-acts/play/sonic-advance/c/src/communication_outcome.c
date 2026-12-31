// The screen that says whether the link between the consoles worked, then opens the players' results or the main menu.
#include "background.h"
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"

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

  t = TaskCreate(CODE(Task_MultipackOutcomeScreen), sizeof(struct CommunicationOutcomeScreen), 0x2000, 0, NULL);
  screen = TASK_DATA(t);
  screen->outcome = outcome;
  screen->framesLeft = 120;
  screen->qScroll = 0;

  for (i = 0, count = 0; i < MAX_PLAYERS; i++) {
    if ((gMultiplayerConnections >> i) & 1) {
      count++;
    }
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
  DrawBackground(bg);

  m4aSongNumStart(gUnknown_084A691E[outcome]);
}

/** Task_MultipackOutcomeScreen, 0x0803C3B0: the outcome shown, with a picture for each player when the link worked and
 *  the message going by, for two seconds; then it fades out and opens the players' results, or stops the link and opens
 *  the main menu. */
void Task_MultipackOutcomeScreen(void) {
  struct Sprite *s;
  struct CommunicationOutcomeScreen *screen = TASK_DATA(gCurTask);
  u32 i;

  s = &screen->character;
  UpdateSpriteAnimation(s);

  if (screen->outcome == OUTCOME_CONNECTION_SUCCESS) {
    u32 left = screen->numPlayers;
    s->x = gUnknown_084A6910[screen->numPlayers];
    while (left != 0) {
      DisplaySprite(s);
      s->x += 42;
      left--;
    }
  } else {
    DisplaySprite(s);
  }

  {
    s32 width = gUnknown_084A6908[screen->outcome];
    s32 x;

    screen->qScroll += 0x80;
    if (screen->qScroll > width << 8) {
      screen->qScroll -= width << 8;
    }

    s = &screen->message;
    UpdateSpriteAnimation(s);
    x = (screen->qScroll >> 8) - width;
    while (251 - x > -11) {
      s->x = 251 - x;
      DisplaySprite(s);
      x += width;
    }

    s = &screen->band;
    s->y = 21;
    for (i = 0; i < 8; i++) {
      s->x = i * 32;
      DisplaySprite(s);
    }
  }

  if (screen->framesLeft != 0) {
    screen->framesLeft--;
    if (gBldRegs.bldY != 0) {
      gBldRegs.bldY--;
    }
    return;
  }

  if (gBldRegs.bldY != 16) {
    gBldRegs.bldY++;
  } else {
    u8 outcome = screen->outcome;
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    if (outcome == OUTCOME_CONNECTION_SUCCESS) {
      CreateMultiplayerResultsScreen(0);
    } else {
      gMultiSioEnabled = FALSE;
      MultiSioStop();
      MultiSioInit(0);
      gTilemapsRef = gTilemaps;
      CreateMainMenu(1);
    }
  }
}

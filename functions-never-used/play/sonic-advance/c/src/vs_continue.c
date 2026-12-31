// The multiplayer game's continue screen, after a round: whether to play on, which the first console's player picks for
// all of them.
#include "background.h"
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "multiplayer.h"
#include "task.h"
#include "ui.h"

void m4aSongNumStop(u16 n);
void LinkCommunicationError(void);
void CreateMultiplayerResultsScreen(u8 mode);
void sub_8018538(void);

void Task_MultiplayerContinueScreen(void);
void sub_806B534(void);
void sub_806B5A4(void);
void TaskDestructor_MultiplayerContinueScreen(struct Task *t);

#define SONG_CONTINUE 155
#define SE_SELECT 106
#define SE_MENU_CURSOR_MOVE 108
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define IS_MULTI_PLAYER (gGameMode > 1)
#define NUM_LANGUAGES 2
#define NUM_CONTINUE_WORDS 3
#define ANIM_CONTINUE_CURSOR 858
#define ANIM_VS_WAIT 903
#define TILEMAP_CONTINUE 80
// what the consoles send while the choice is open, and once it is made
#define PACKET_CHOOSING 0xA0
#define PACKET_CHOSEN 0xA1
// how many frames a console may say nothing, and how many before that is looked at
#define MAX_MISSING_HEARTBEATS 180
#define FRAMES_BEFORE_CHECKS 120

/** The screen's task: its background, its three pictures of words, the cursor, the picture of the choice, the one that
 *  says to wait, its fade, the choice, its first frames counted, and whether it is made. */
struct ContinueScreen {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Sprite words[NUM_CONTINUE_WORDS];
  /* 0x0D0 */ struct Sprite cursor;
  /* 0x100 */ struct Sprite picture;
  /* 0x130 */ struct Sprite wait;
  /* 0x160 */ struct StrcUi_805423C fade;
  /* 0x16C */ u8 choice;
  /* 0x16E */ u16 frames;
  /* 0x170 */ u8 chosen;
};

/** The words' animations, pictures, tiles and places. */
extern const u16 gUnknown_08684648[NUM_CONTINUE_WORDS][NUM_LANGUAGES];
extern const u8 gUnknown_08684654[NUM_CONTINUE_WORDS][NUM_LANGUAGES];
extern const u8 gUnknown_0868465A[NUM_CONTINUE_WORDS];
extern const u8 gUnknown_08684666[NUM_CONTINUE_WORDS][2];
/** The choice's animation and picture, and where the cursor goes. */
extern const u16 gUnknown_0868465E[2];
extern const u16 gUnknown_08684662[2];
extern const u8 gUnknown_0868466C[3];

/** CreateMultiplayerContinueScreen, 0x0806ACA8: the continue screen, its song, how fast a held key repeats, its task
 *  with its pictures, and the first step of its fade. */
void CreateMultiplayerContinueScreen(void) {
  s32 language;
  struct Background *bg;
  struct StrcUi_805423C *fade;
  struct ContinueScreen *screen;
  u8 i;
  struct Sprite *s;

  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  m4aSongNumStart(SONG_CONTINUE);
  language = gLoadedSaveGame.uiLanguage;

  for (i = 0; i < 10; i++) {
    gKeysFirstRepeatIntervals[i] = 20;
    gKeysContinuedRepeatIntervals[i] = 8;
  }

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1E00;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;

  screen = TASK_DATA(TaskCreate(CODE(Task_MultiplayerContinueScreen), sizeof(struct ContinueScreen), 0x2000, 0, CODE(TaskDestructor_MultiplayerContinueScreen)));
  fade = &screen->fade;
  screen->choice = 0;
  screen->frames = 0;
  screen->chosen = 0;

  bg = &screen->bg;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TILEMAP_CONTINUE;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  DrawBackground(bg);

  for (i = 0; i < NUM_CONTINUE_WORDS; i++) {
    s = &screen->words[i];
    s->graphics.dest = VramMalloc(gUnknown_0868465A[i]);
    s->graphics.anim = gUnknown_08684648[i][language];
    s->variant = gUnknown_08684654[i][language];
    s->x = gUnknown_08684666[i][0];
    s->y = gUnknown_08684666[i][1];
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->oamFlags = 0x480;
    s->frameFlags = 0;
  }

  s = &screen->cursor;
  s->graphics.dest = VramMalloc(28);
  s->graphics.anim = ANIM_CONTINUE_CURSOR;
  s->variant = 0;
  s->x = 23;
  s->y = 57;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0;

  s = &screen->picture;
  s->graphics.dest = VramMalloc(35);
  s->graphics.anim = gUnknown_0868465E[1];
  s->variant = gUnknown_08684662[1];
  s->x = 101;
  s->y = 81;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0;

  s = &screen->wait;
  s->x = 120;
  s->y = 80;
  s->graphics.dest = VramMalloc(12);
  s->oamFlags = 0x80;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_VS_WAIT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 0x10;
  sub_805423C(fade);
}

/** Task_MultiplayerContinueScreen, 0x0806AF94: the continue screen: a console silent for too long ends the link; once
 *  it has faded in, the first console's left and right change the choice and its A makes it, when every other is there,
 *  and the others show it and that they wait. */
void Task_MultiplayerContinueScreen(void) {
  struct Sprite *s;
  struct StrcUi_805423C *fade;
  u32 allThere;
  u32 i;
  u32 j;
  struct ContinueScreen *screen = TASK_DATA(gCurTask);
  union SioPacket *packet;

  fade = &screen->fade;
  if (screen->frames > FRAMES_BEFORE_CHECKS) {
    if (IS_MULTI_PLAYER) {
      for (i = 0; i < MAX_PLAYERS && ((gMultiplayerConnections >> i) & 1); i++) {
        if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) {
          if (gMultiplayerMissingHeartbeats[i]++ > MAX_MISSING_HEARTBEATS) {
            TasksDestroyInPriorityRange(0, 0xFFFF);
            gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
            gBgSpritesCount = 0;
            gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
            LinkCommunicationError();
            return;
          }
        } else {
          gMultiplayerMissingHeartbeats[i] = 0;
        }
      }
    }
  } else {
    screen->frames++;
  }

  if (sub_805423C(fade)) {
    gDispCnt &= 0x9FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;

    packet = &gSioRecv[0];
    if (packet->menu.kind == PACKET_CHOOSING) {
      if (screen->choice != packet->menu.value) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        if (!(gMultiSioStatusFlags & SIO_PARENT)) {
          screen->choice = packet->menu.value;
        }
      }
    } else if (packet->menu.kind == PACKET_CHOSEN) {
      if (screen->choice != packet->menu.value) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        screen->choice = packet->menu.value;
      }
      m4aSongNumStart(SE_SELECT);
      fade->unk4 = 1;
      fade->unk6 = 0;
      gCurTask->main = CODE(sub_806B534);
    }

    packet = &gSioSend;
    packet->menu.kind = PACKET_CHOOSING;
    packet->menu.value = screen->choice;
    if (gMultiSioStatusFlags & SIO_PARENT) {
      if (screen->chosen == 0) {
        if (gRepeatedKeys & DPAD_RIGHT) {
          screen->choice = 1;
        } else if (gRepeatedKeys & DPAD_LEFT) {
          screen->choice = 0;
        }

        packet->menu.value = screen->choice;
        if (gPressedKeys & A_BUTTON) {
          allThere = TRUE;
          for (j = 0; j < MAX_PLAYERS; j++) {
            if (j != SIO_ID()) {
              if (!((gMultiplayerConnections >> j) & 1)) {
                break;
              }
              packet = &gSioRecv[j];
              if (packet->menu.kind != PACKET_CHOOSING) {
                allThere = FALSE;
              }
            }
          }

          if (allThere) {
            gSioSend.menu.kind = PACKET_CHOSEN;
            screen->chosen = 1;
          }
        }
      } else {
        packet->menu.kind = PACKET_CHOSEN;
      }
    } else {
      s = &screen->wait;
      UpdateSpriteAnimation(s);
      DisplaySprite(s);
    }
  }

  s = &screen->picture;
  s->graphics.anim = gUnknown_0868465E[screen->choice];
  s->variant = gUnknown_08684662[screen->choice];
  sub_806B5A4();
}

/** 0x0806B238, sub_806B534: the continue screen fading out, then another round, or the players' results. */
void sub_806B534(void) {
  struct ContinueScreen *screen = TASK_DATA(gCurTask);

  if (sub_805423C(&screen->fade)) {
    u8 choice;

    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    choice = screen->choice;
    m4aSongNumStop(SONG_CONTINUE);
    TaskDestroy(gCurTask);

    if (choice == 0) {
      sub_8018538();
    } else {
      CreateMultiplayerResultsScreen(2);
    }
  } else {
    sub_806B5A4();
  }
}

/** 0x0806B2A8, sub_806B5A4: the continue screen drawn: its words, the cursor by the choice, and the choice's picture. */
void sub_806B5A4(void) {
  struct Sprite *s;
  u8 choice;
  u8 i;
  struct ContinueScreen *screen = TASK_DATA(gCurTask);

  choice = screen->choice;
  for (i = 0; i < NUM_CONTINUE_WORDS; i++) {
    s = &screen->words[i];
    s->prevVariant = -1;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  s = &screen->cursor;
  s->x = gUnknown_0868466C[choice];
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &screen->picture;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_MultiplayerContinueScreen, 0x0806B324: the continue screen's pictures freed. */
void TaskDestructor_MultiplayerContinueScreen(struct Task *t) {
  struct ContinueScreen *screen = TASK_DATA(t);
  u8 i;

  for (i = 0; i < NUM_CONTINUE_WORDS; i++) {
    VramFree(screen->words[i].graphics.dest);
  }

  VramFree(screen->cursor.graphics.dest);
  VramFree(screen->picture.graphics.dest);
  VramFree(screen->wait.graphics.dest);
}

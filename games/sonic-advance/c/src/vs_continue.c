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
#include "time.h"
#include "time_link.h"
#include "time_told.h"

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
  TIME(0x0806AF94, 0x0806AFB4, screen->frames <= FRAMES_BEFORE_CHECKS ? 0x0806B05Du : 0x0806AFB7u, IW, IW, IW);
  if (screen->frames > FRAMES_BEFORE_CHECKS) {
    TIME(0x0806AFB6, 0x0806AFBC, !IS_MULTI_PLAYER ? 0x0806B061u : 0x0806AFBFu, IW);
    if (IS_MULTI_PLAYER) {
      TIME_LINK_BY(0x0806AFBE, 0x0806B044, 0x0806B058, 0x0806B05A, 0x0806B060);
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
    TIME(0x0806B05C, 0x0806B05E, 0x0806B061u, IW);
    screen->frames++;
  }

  TIME(0x0806B060, 0x0806B064, 0x08054209u);
  if (TOLD(sub_805423C(fade), TIME(0x0806B066, 0x0806B070, told ? 0x0806B075u : 0x0806B073u);
           if (!told) TIME(0x0806B072, 0x0806B072, 0x0806B1FFu))) {
    gDispCnt &= 0x9FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;

    packet = &gSioRecv[0];
#ifndef MATCHING
    TIME(0x0806B074, 0x0806B08C, packet->menu.kind != PACKET_CHOOSING ? 0x0806B0C9u : 0x0806B08Fu, IW, IW, IW, IW, IW);
    if (packet->menu.kind != PACKET_CHOOSING) TIME(0x0806B0C8, 0x0806B0CA, packet->menu.kind != PACKET_CHOSEN ?
                                                   0x0806B0FBu : 0x0806B0CDu);
#endif
    if (packet->menu.kind == PACKET_CHOOSING) {
      TIME(0x0806B08E, 0x0806B09A, screen->choice == packet->menu.value ? 0x0806B0FBu : 0x0806B09Du, IW, IW);
      if (screen->choice != packet->menu.value) {
        TIME(0x0806B09C, 0x0806B0A0, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        TIME(0x0806B0A2, 0x0806B0AC, gMultiSioStatusFlags & SIO_PARENT ? 0x0806B0FBu : 0x0806B0AFu, IW);
        if (!(gMultiSioStatusFlags & SIO_PARENT)) {
          TIME(0x0806B0AE, 0x0806B0B2, 0x0806B0FBu, IW, IW);
          screen->choice = packet->menu.value;
        }
      }
    } else if (packet->menu.kind == PACKET_CHOSEN) {
      TIME(0x0806B0CC, 0x0806B0D8, screen->choice == packet->menu.value ? 0x0806B0E5u : 0x0806B0DBu, IW, IW);
      if (screen->choice != packet->menu.value) {
        TIME(0x0806B0DA, 0x0806B0DE, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        TIME(0x0806B0E0, 0x0806B0E2, 0x0806B0E5u, IW, IW);
        screen->choice = packet->menu.value;
      }
      TIME(0x0806B0E4, 0x0806B0E8, 0x080977E5u);
      m4aSongNumStart(SE_SELECT);
      TIME(0x0806B0EA, 0x0806B0F8, 0x0806B0FBu, IW, IW, IW, IW);
      fade->unk4 = 1;
      fade->unk6 = 0;
      gCurTask->main = CODE(sub_806B534);
    }

    packet = &gSioSend;
    packet->menu.kind = PACKET_CHOOSING;
    packet->menu.value = screen->choice;
    TIME(0x0806B0FA, 0x0806B114, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0806B1E7u : 0x0806B117u, IW, IW, IW, IW);
    if (gMultiSioStatusFlags & SIO_PARENT) {
      TIME(0x0806B116, 0x0806B11E, screen->chosen != 0 ? 0x0806B1DDu : 0x0806B121u, IW);
      if (screen->chosen == 0) {
#ifndef MATCHING
        TIME(0x0806B120, 0x0806B12A, !(gRepeatedKeys & DPAD_RIGHT) ? 0x0806B145u : 0x0806B12Du, IW);
        if (!(gRepeatedKeys & DPAD_RIGHT)) TIME(0x0806B144, 0x0806B14A, !(gRepeatedKeys & DPAD_LEFT) ? 0x0806B151u :
                                                0x0806B14Du);
#endif
        if (gRepeatedKeys & DPAD_RIGHT) {
          TIME(0x0806B12C, 0x0806B12E, 0x0806B14Fu);
          TIME(0x0806B14E, 0x0806B14E, 0x0806B151u, IW);
          screen->choice = 1;
        } else if (gRepeatedKeys & DPAD_LEFT) {
          TIME(0x0806B14C, 0x0806B14C, 0x0806B14Fu);
          TIME(0x0806B14E, 0x0806B14E, 0x0806B151u, IW);
          screen->choice = 0;
        }

        packet->menu.value = screen->choice;
        TIME(0x0806B150, 0x0806B16A, !(gPressedKeys & A_BUTTON) ? 0x0806B1FFu : 0x0806B16Du, IW, IW, IW);
        if (gPressedKeys & A_BUTTON) {
          allThere = TRUE;
          for (j = 0; j < MAX_PLAYERS; j++) {
#ifndef MATCHING
            if (j == 0) TIME(0x0806B16C, 0x0806B17A, j == SIO_ID() ? 0x0806B199u : 0x0806B17Du, 0x04000128u);
            else TIME(0x0806B19E, 0x0806B1A8, j == SIO_ID() ? 0x0806B199u : 0x0806B1ABu, 0x04000128u);
#endif
            if (j != SIO_ID()) {
#ifndef MATCHING
              if (j == 0) TIME(0x0806B17C, 0x0806B184, !((gMultiplayerConnections >> j) & 1) ? 0x0806B1B9u :
                               0x0806B187u, IW);
              else TIME(0x0806B1AA, 0x0806B1B6, (gMultiplayerConnections >> j) & 1 ? 0x0806B187u : 0x0806B1B9u, IW);
#endif
              if (!((gMultiplayerConnections >> j) & 1)) {
                break;
              }
              packet = &gSioRecv[j];
              TIME(0x0806B186, 0x0806B194, packet->menu.kind == PACKET_CHOOSING ? 0x0806B199u : 0x0806B197u, IW);
              if (packet->menu.kind != PACKET_CHOOSING) {
                TIME(0x0806B196, 0x0806B196, 0x0806B199u);
                allThere = FALSE;
              }
            }
            TIME(0x0806B198, 0x0806B19C, j + 1 >= MAX_PLAYERS ? 0x0806B1B9u : 0x0806B19Fu);
          }

          TIME(0x0806B1B8, 0x0806B1BA, !allThere ? 0x0806B1FFu : 0x0806B1BDu);
          if (allThere) {
            TIME(0x0806B1BC, 0x0806B1CA, 0x0806B1FFu, IW, IW);
            gSioSend.menu.kind = PACKET_CHOSEN;
            screen->chosen = 1;
          }
        }
      } else {
        TIME(0x0806B1DC, 0x0806B1E4, 0x0806B1FFu, IW);
        packet->menu.kind = PACKET_CHOSEN;
      }
    } else {
      s = &screen->wait;
      TIME(0x0806B1E6, 0x0806B1F0, 0x080034CDu);
      UpdateSpriteAnimation(s);
      TIME(0x0806B1F2, 0x0806B1F6, 0x08004159u);
      DisplaySprite(s);
      TIME(0x0806B1F8, 0x0806B1FC, 0x0806B1FFu);
    }
  }

  s = &screen->picture;
  s->graphics.anim = gUnknown_0868465E[screen->choice];
  s->variant = gUnknown_08684662[screen->choice];
  TIME(0x0806B1FE, 0x0806B222, 0x0806B2A9u, IW, ROM, IW, IW, ROM, IW);
  sub_806B5A4();
  TIME(0x0806B224, 0x0806B22C, BACK);
}

/** 0x0806B238, sub_806B534: the continue screen fading out, then another round, or the players' results. */
void sub_806B534(void) {
  struct ContinueScreen *screen = TASK_DATA(gCurTask);

  TIME(0x0806B238, 0x0806B246, 0x08054209u, IW, IW);
  if (TOLD(sub_805423C(&screen->fade), TIME(0x0806B248, 0x0806B24C, !told ? 0x0806B29Du : 0x0806B24Fu);)) {
    u8 choice;

    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    choice = screen->choice;
    TIME(0x0806B24E, 0x0806B26A, 0x080978B1u, IW, IW, IW, IW, IW);
    m4aSongNumStop(SONG_CONTINUE);
    TIME(0x0806B26C, 0x0806B270, 0x08001621u, IW);
    TaskDestroy(gCurTask);

    TIME(0x0806B272, 0x0806B274, choice != 0 ? 0x0806B295u : 0x0806B277u);
    if (choice == 0) {
      TIME(0x0806B276, 0x0806B278, 0x080184EDu);
      sub_8018538();
      TIME(0x0806B27A, 0x0806B27A, 0x0806B2A1u);
    } else {
      TIME(0x0806B294, 0x0806B298, 0x0803A921u);
      CreateMultiplayerResultsScreen(2);
      TIME(0x0806B29A, 0x0806B29A, 0x0806B2A1u);
    }
  } else {
    TIME(0x0806B29C, 0x0806B29E, 0x0806B2A9u);
    sub_806B5A4();
  }
  TIME(0x0806B2A0, 0x0806B2A4, BACK);
}

/** 0x0806B2A8, sub_806B5A4: the continue screen drawn: its words, the cursor by the choice, and the choice's picture. */
void sub_806B5A4(void) {
  struct Sprite *s;
  u8 choice;
  u8 i;
  struct ContinueScreen *screen = TASK_DATA(gCurTask);

  choice = screen->choice;
  TIME(0x0806B2A8, 0x0806B2BC, 0x0806B2BFu, IW, IW, IW);
  for (i = 0; i < NUM_CONTINUE_WORDS; i++) {
    s = &screen->words[i];
    s->prevVariant = -1;
    TIME(0x0806B2BE, 0x0806B2D4, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0806B2D6, 0x0806B2DA, 0x08004159u);
    DisplaySprite(s);
    TIME(0x0806B2DC, 0x0806B2E4, i + 1 < NUM_CONTINUE_WORDS ? 0x0806B2BFu : 0x0806B2E7u);
  }

  TIME(0x0806B2E6, 0x0806B2F6, 0x080034CDu, ROM, IW);
  s = &screen->cursor;
  s->x = gUnknown_0868466C[choice];
  UpdateSpriteAnimation(s);
  TIME(0x0806B2F8, 0x0806B2FC, 0x08004159u);
  DisplaySprite(s);

  s = &screen->picture;
  TIME(0x0806B2FE, 0x0806B308, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0806B30A, 0x0806B30E, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0806B310, 0x0806B314, BACK);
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

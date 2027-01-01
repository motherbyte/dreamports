// What a linked game over several cartridges asks once its players are chosen: whether to play in two teams, and then
// which player goes in which.
#include "background.h"
#include "bg_triangles.h"
#include "core.h"
#include "dma.h"
#include "multiplayer.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "time_link.h"
#include "time_memset.h"

void Task_8018ECC(void);
void Task_8019348(void);
void Task_80196FC(void);
void LinkCommunicationError(void);
void CreateCourseSelect(u8 records);
void sub_8062F90(void);
void m4aSongNumStartOrChange(u16 song);

extern u8 gMultiplayerConnections;
extern const s16 gSineTable[];
// how far down the arrow of each player's line is
extern const u8 gUnknown_080B848C[MAX_PLAYERS];

#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 0x100])

#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define SPRITE_FLIP_X 0x400
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_SIDEWAYS (DPAD_RIGHT | DPAD_LEFT)
#define GAME_MODE_RACE 2
#define GAME_MODE_TEAM_RACE 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_CHAO_HUNT 5
/** How many frames in a row a console can miss before the game says the link is broken. */
#define MAX_MISSED_FRAMES 180

/** What the first menu's packets say, the line picked so far and that it's the one, and the second's. */
#define PACKET_CHOOSING 0x34
#define PACKET_CHOSEN 0x35
#define PACKET_TEAM_CHOOSING 0x40
#define PACKET_TEAM_CHOSEN 0x41

/** How far the words across the top run before they come round again, in each menu. */
#define WORDS_WIDTH 136
#define TEAM_WORDS_WIDTH 164

/** How fast the backgrounds turn at most. */
#define BG_SPEED_MAX 0x400
#define ANIM_ARROW 857
#define ANIM_CURSOR 858
#define ANIM_BLACK_RECT 860
#define ANIM_OUTCOME_MESSAGES 889
#define ANIM_TEAM_WORDS 892
#define ANIM_WAIT 903

// what keeps the original compiler's choices of registers in the two menus that draw; nothing in the port
#ifdef MATCHING
#define IN_R4 asm("r4")
#define IN_USE(value) asm("" ::"r"(value))
#define R6_R12_TAKEN() asm("" : : : "r6", "r12")
#define ONE_MORE_STEP() asm("")
#else
#define IN_R4
#define IN_USE(value) ((void)0)
#define R6_R12_TAKEN() ((void)0)
#define ONE_MORE_STEP() ((void)0)
#endif

/** The two menus' task: their backgrounds, the words that run across the top, the black behind them, the lines and
 *  the pointers, the sign the other consoles wait with, how far the words have run, how the backgrounds turn and
 *  where they are, the line pointed at, and whether it's been picked. */
struct TeamMenu {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Background bg2;
  /* 0x080 */ struct Sprite words;
  /* 0x0B0 */ struct Sprite band;
  /* 0x0E0 */ struct Sprite lines[MAX_PLAYERS];
  /* 0x1A0 */ struct Sprite pointer;
  /* 0x1D0 */ struct Sprite versus;
  /* 0x200 */ struct Sprite wait;
  /* 0x230 */ s32 qRun;
  /* 0x234 */ u16 frames;
  /* 0x236 */ s16 qBgSpeed;
  /* 0x238 */ u16 bgAngle;
  /* 0x23A */ u16 qBgSpeedX;
  /* 0x23C */ s16 qBgSpeedY;
  /* 0x23E */ s16 qBgX;
  /* 0x240 */ u16 qBgY;
  /* 0x242 */ u16 qBg2X;
  /* 0x244 */ u16 qBg2Y;
  /* 0x246 */ u8 line;
  /* 0x247 */ u8 picked;
};

/** sub_8018AE0, 0x08018A94: the first menu's screen and song, single play or team play, and its task. */
void sub_8018AE0(void) {
  u8 *tiles;
  struct Background *bg;
  struct Sprite *s;

  struct TeamMenu *menu;

  tiles = (u8 *)OBJ_VRAM0;
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  gDispCnt = 0x1340;
  gBgCntRegs[0] = 0x1E03;
  gBgCntRegs[1] = 0x1F06;
  TIME(0x08018A94, 0x08018AD4, 0x08001589u, IW, IW, IW, IW, IW, IW, IW);
  menu = TASK_DATA(TaskCreate(CODE(Task_8018ECC), sizeof(struct TeamMenu), 0x2000, 0, NULL));
  bg = &menu->bg;
  menu->frames = 0;
  menu->qBgSpeed = 0;
  menu->bgAngle = 0;
  menu->picked = 0;
  menu->line = 1;
  menu->qRun = 0;
  menu->qBgSpeedX = 0;
  menu->qBgSpeedY = 0;
  menu->qBgX = 0;
  menu->qBgY = 0;

  s = &menu->words;
  s->x = 0;
  s->y = 0x19;
  s->graphics.dest = tiles;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  menu->words.variant = 2;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  menu->words.prevVariant = 0xFF;
  menu->words.animSpeed = SPRITE_ANIM_SPEED_1;
  menu->words.palId = 0;
  s->frameFlags = 0;
  TIME(0x08018AD6, 0x08018B68, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  tiles += 0x340;
  s = &menu->band;
  s->x = 0;
  s->y = 0xE;
  s->graphics.dest = tiles;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BLACK_RECT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08018B6A, 0x08018BBA, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  tiles += 0x180;
  s = &menu->lines[0];
  s->x = 0x35;
  s->y = 0x58;
  s->graphics.dest = tiles;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_OUTCOME_MESSAGES;
  s->variant = 2;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08018BBC, 0x08018C10, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  tiles += 0x180;
  s = &menu->lines[1];
  s->x = 0xB7;
  s->y = 0x58;
  s->graphics.dest = tiles;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_OUTCOME_MESSAGES;
  s->variant = 3;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08018C12, 0x08018C5C, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  tiles += 0x100;
  s = &menu->lines[2];
  s->x = 25;
  s->y = 73;
  s->graphics.dest = tiles;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CURSOR;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08018C5E, 0x08018CB0, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  tiles += 0x380;
  s = &menu->wait;
  s->x = 120;
  s->y = 80;
  s->graphics.dest = tiles;
  s->oamFlags = 0x80;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WAIT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x2000;
  TIME(0x08018CB2, 0x08018D06, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 0xF000);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = 81;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 30;
  bg->targetTilesY = 20;
  bg->paletteOffset = 0;
  bg->flags = 0;
  TIME(0x08018D08, 0x08018D3E, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  bg = &menu->bg2;
  bg->graphics.dest = (void *)(VRAM + 0x4000);
  bg->graphics.anim = 0;
  bg->layoutVram = (void *)(VRAM + 0xF800);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = 82;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 32;
  bg->targetTilesY = 32;
  bg->paletteOffset = 0;
  bg->flags = 1;
  TIME(0x08018D40, 0x08018D72, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  TIME(0x08018D74, 0x08018D78, 0x08097811u);
  m4aSongNumStartOrChange(3);

  gRepeatedKeys = 0;
  gPressedKeys = 0;
  gInput = 0;
  gWinRegs[5] = 0x3F;
  gBldRegs.bldCnt = 0x3F46;
  gBldRegs.bldAlpha = 0xA10;
  gWinRegs[2] = 0xA0;
  TIME(0x08018D7A, 0x08018DAA, BACK, IW, IW, IW, IW, IW, IW, IW);
}

/** Task_8018ECC, 0x08018E80: the first menu. The first console picks for all, and the others follow what it sends and
 *  show their sign. Team play goes on to the second menu, single play to the courses. A console not heard from for
 *  three seconds ends it all with the link's error. */
void Task_8018ECC(void) {
  struct TeamMenu *menu = TASK_DATA(gCurTask);
  struct Sprite *s;
  s32 i;
  u32 id;
  s16 x;
  bool32 ready;
  u32 kind;
  union SioPacket *recv;
#ifndef MATCHING
  bool32 knownParent = FALSE;
#endif

  menu->frames++;
  TIME(0x08018E80, 0x08018EA6, gGameMode <= 1 ? 0x08018F31u : 0x08018EA9u, IW, IW, IW, IW, IW);
  if (gGameMode > 1) {
    TIME_LINK(0x08018EA8, 0x08018F18, 0x08018F2E, 0x08018F30);
    for (id = 0; id < MAX_PLAYERS && (gMultiplayerConnections >> id) & 1; id++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSED_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }
  }

  recv = gSioRecv;
  kind = recv->menu.kind;
  TIME(0x08018F30, 0x08018F36, kind != PACKET_CHOOSING ? 0x08018F6Du : 0x08018F39u, IW);
  if (kind == PACKET_CHOOSING) {
    TIME(0x08018F38, 0x08018F42, menu->line != recv->menu.value ? 0x08018F47u : 0x08018F45u, IW, IW);
    if (menu->line != recv->menu.value) {
      TIME(0x08018F46, 0x08018F4A, 0x080977E5u);
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      TIME(0x08018F4C, 0x08018F56, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x08018F5Bu : 0x08018F59u, IW);
      if (!(gMultiSioStatusFlags & SIO_PARENT)) {
        menu->line = recv->menu.value;
        TIME(0x08018F5A, 0x08018F5E, 0x08019089u, IW, IW);
      }
#ifndef MATCHING
      else {
        // (the first console goes past the look at whether it is the first)
        TIME(0x08018F58, 0x08018F58, 0x08019095u);
        knownParent = TRUE;
      }
#endif
    }
#ifndef MATCHING
    else TIME(0x08018F44, 0x08018F44, 0x08019089u);
#endif
  } else if (kind == PACKET_CHOSEN) {
    TIME(0x08018F6C, 0x08018F6E, 0x08018F71u);
    ready = TRUE;
    TIME(0x08018F70, 0x08018F7C, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x08018FB9u : 0x08018F7Fu, IW);
    if (gMultiSioStatusFlags & SIO_PARENT) {
#ifndef MATCHING
      TIME(0x08018F7E, 0x08018F8A, !((gMultiplayerConnections >> 1) & 1) ? 0x08018FBDu : 0x08018F8Du, IW);
      if ((gMultiplayerConnections >> 1) & 1) TIME(0x08018F8C, 0x08018F90, 0x08018F93u);
#endif
      for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
        TIME(0x08018F92, 0x08018F96, gSioRecv[i].menu.kind >= PACKET_CHOSEN ? 0x08018F9Bu : 0x08018F99u, IW);
        if (gSioRecv[i].menu.kind < PACKET_CHOSEN) {
          TIME(0x08018F98, 0x08018F98, 0x08018F9Bu);
          ready = FALSE;
        }
#ifndef MATCHING
        TIME(0x08018F9A, 0x08018FA0, i + 1 >= MAX_PLAYERS ? 0x08018FBDu : 0x08018FA3u);
        if (i + 1 < MAX_PLAYERS) TIME(0x08018FA2, 0x08018FAA, (gMultiplayerConnections >> (i + 1)) & 1 ? 0x08018F93u :
                                      0x08018FADu, IW);
        if (i + 1 < MAX_PLAYERS && !((gMultiplayerConnections >> (i + 1)) & 1)) TIME(0x08018FAC, 0x08018FAC,
                                                                                     0x08018FBDu);
#endif
      }
    } else {
      register union SioPacket *out IN_R4 = &gSioSend;
      out->menu.kind = kind;
      TIME(0x08018FB8, 0x08018FBA, 0x08018FBDu, IW);
    }

    TIME(0x08018FBC, 0x08018FBE, !ready ? 0x08019089u : 0x08018FC1u);
    if (ready) {
      TIME(0x08018FC0, 0x08018FCA, menu->line == recv->menu.value ? 0x08018FD7u : 0x08018FCDu, IW, IW);
      if (menu->line != recv->menu.value) {
        TIME(0x08018FCC, 0x08018FD0, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        menu->line = recv->menu.value;
        TIME(0x08018FD2, 0x08018FD4, 0x08018FD7u, IW, IW);
      }
      TIME(0x08018FD6, 0x08018FDA, 0x080977E5u);
      m4aSongNumStart(SE_SELECT);
      TIME(0x08018FDC, 0x08018FE0, menu->line != 0 ? 0x08019015u : 0x08018FE3u, IW);

      if (menu->line == 0) {
        TIME(0x08018FE2, 0x08018FE8, gGameMode != GAME_MODE_RACE ? 0x08018FFDu : 0x08018FEBu, IW);
        if (gGameMode == GAME_MODE_RACE) {
          TIME(0x08018FEA, 0x08018FEC, 0x08018FFFu);
          gGameMode = GAME_MODE_TEAM_RACE;
        } else {
          TIME(0x08018FFC, 0x08018FFC, 0x08018FFFu);
          gGameMode = GAME_MODE_TEAM_CHAO_HUNT;
        }
        gCurTask->main = CODE(Task_8019348);
        TIME(0x08018FFE, 0x08019008, 0x080192EFu, IW, IW, IW);
        TIME(0x080192EE, 0x080192FA, BACK);
        return;
      }

      TIME(0x08019014, 0x0801901A, gGameMode == GAME_MODE_RACE ? 0x0801901Fu : 0x0801901Du, IW);
      if (gGameMode == GAME_MODE_RACE) {
        gGameMode = GAME_MODE_RACE;
      } else {
        TIME(0x0801901C, 0x0801901C, 0x0801901Fu);
        gGameMode = GAME_MODE_CHAO_HUNT;
      }
      TIME(0x0801901E, 0x08019026, 0x08001621u, IW, IW);
      TaskDestroy(gCurTask);
      TIME(0x08019028, 0x0801902E, gGameMode != GAME_MODE_RACE ? 0x08019041u : 0x08019031u, IW);
      if (gGameMode == GAME_MODE_RACE) {
        TIME(0x08019030, 0x08019034, 0x08061915u);
        CreateCourseSelect(0);
        TIME(0x08019036, 0x08019036, 0x080192EFu);
      } else {
        TIME(0x08019040, 0x08019042, 0x08062F5Du);
        sub_8062F90();
        TIME(0x08019044, 0x08019044, 0x080192EFu);
      }
      TIME(0x080192EE, 0x080192FA, BACK);
      return;
    }
  } else if (kind > PACKET_CHOSEN) {
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    LinkCommunicationError();
    return;
  }
#ifndef MATCHING
  else {
    TIME(0x08018F6C, 0x08018F6E, 0x08019047u);
    TIME(0x08019046, 0x08019048, 0x08019089u);
  }
  if (!knownParent) TIME(0x08019088, 0x08019092, !(gMultiSioStatusFlags & SIO_PARENT) ? 0x0801916Du : 0x08019095u, IW);
#endif

  if (gMultiSioStatusFlags & SIO_PARENT) {
    bool32 all = TRUE;
    union SioPacket *send = &gSioSend;

    send->menu.kind = PACKET_CHOOSING;
    R6_R12_TAKEN();
    TIME(0x08019094, 0x080190A6, menu->picked != 0 ? 0x080190E1u : 0x080190A9u, IW, IW);
    if (menu->picked == 0) {
      TIME(0x080190A8, 0x080190B2, !(gInput & DPAD_RIGHT) ? 0x080190D1u : 0x080190B5u, IW);
      if (gInput & DPAD_RIGHT) {
        menu->line = 1;
        TIME(0x080190B4, 0x080190BA, 0x080190E1u, IW);
      } else if (gInput & DPAD_LEFT) {
        menu->line = 0;
        TIME(0x080190D0, 0x080190D6, 0x080190D9u);
        TIME(0x080190D8, 0x080190DE, 0x080190E1u, IW);
      }
#ifndef MATCHING
      else TIME(0x080190D0, 0x080190D6, 0x080190E1u);
#endif
    }
    send->menu.value = menu->line;
#ifndef MATCHING
    TIME(0x080190E0, 0x08019102, !((gMultiplayerConnections >> 1) & 1) ? 0x08019127u : 0x08019105u, IW, IW, IW);
    if ((gMultiplayerConnections >> 1) & 1) TIME(0x08019104, 0x0801910A, 0x0801910Du);
#endif

    for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
      TIME(0x0801910C, 0x08019110, gSioRecv[i].menu.kind >= PACKET_CHOOSING ? 0x08019115u : 0x08019113u, IW);
      if (gSioRecv[i].menu.kind < PACKET_CHOOSING) {
        TIME(0x08019112, 0x08019112, 0x08019115u);
        all = FALSE;
      }
#ifndef MATCHING
      TIME(0x08019114, 0x0801911A, i + 1 >= MAX_PLAYERS ? 0x08019127u : 0x0801911Du);
      if (i + 1 < MAX_PLAYERS) TIME(0x0801911C, 0x08019124, (gMultiplayerConnections >> (i + 1)) & 1 ? 0x0801910Du :
                                    0x08019127u, IW);
#endif
    }
#ifndef MATCHING
    TIME(0x08019126, 0x08019128, !all ? 0x08019137u : 0x0801912Bu);
    if (all) TIME(0x0801912A, 0x08019134, gPressedKeys & A_BUTTON ? 0x08019141u : 0x08019137u, IW);
    if (!all || !(gPressedKeys & A_BUTTON)) TIME(0x08019136, 0x0801913E, menu->picked == 0 ? 0x08019191u : 0x08019141u,
                                                 IW);
#endif
    if ((all && (gPressedKeys & A_BUTTON)) || menu->picked != 0) {
      send->menu.kind = PACKET_CHOSEN;
      send->menu.value = menu->line;
      menu->picked = 1;
      TIME(0x08019140, 0x08019156, 0x08019191u, IW, IW, IW, IW);
    }
  } else {
    register union SioPacket *out IN_R4 = &gSioSend;
    out->menu.kind = PACKET_CHOOSING;
    s = &menu->wait;
    IN_USE(out);
    TIME(0x0801916C, 0x0801917C, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0801917E, 0x08019182, 0x08004159u);
    DisplaySprite(s);
    TIME(0x08019184, 0x0801918E, 0x08019191u);
  }

  s = &menu->lines[2];
  s->x = menu->line * 131 + 25;
  menu->qBgSpeed += 16;
  TIME(0x08019190, 0x080191BC, menu->qBgSpeed <= BG_SPEED_MAX ? 0x080191C1u : 0x080191BFu, IW, IW, IW, IW);
  if (menu->qBgSpeed > BG_SPEED_MAX) {
    TIME(0x080191BE, 0x080191BE, 0x080191C1u, IW);
    menu->qBgSpeed = BG_SPEED_MAX;
  }
  TIME(0x080191C0, 0x080191C4, menu->line != 0 ? 0x080191E1u : 0x080191C7u, IW);
  if (menu->line == 0) {
    TIME(0x080191C6, 0x080191D0, 0x080191EBu, IW);
    menu->bgAngle = (menu->bgAngle + 1) & 0x3FF;
  } else {
    TIME(0x080191E0, 0x080191E8, 0x080191EBu, IW);
    menu->bgAngle = (menu->bgAngle - 1) & 0x3FF;
  }

  menu->qBgSpeedX = (menu->qBgSpeed * (COS(menu->bgAngle) >> 6)) >> 8;
  menu->qBgSpeedY = (menu->qBgSpeed * (SIN(menu->bgAngle) >> 6)) >> 8;
  menu->qBgX += menu->qBgSpeedX;
  menu->qBgY += menu->qBgSpeedY;
  gBgScrollRegs[1][0] = (s16)menu->qBgX >> 8;
  gBgScrollRegs[1][1] = (s16)menu->qBgY >> 8;

  menu->qRun += 0x80;
  TIME(0x080191EA, 0x08019278, menu->qRun <= WORDS_WIDTH << 8 ? 0x08019281u : 0x0801927Bu, IW, IW, IW, ROM,
       (u32)(COS(menu->bgAngle) >> 6), IW, IW, IW, ROM, (u32)(SIN(menu->bgAngle) >> 6), IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW);
  if (menu->qRun > WORDS_WIDTH << 8) {
    TIME(0x0801927A, 0x0801927E, 0x08019281u, IW);
    menu->qRun -= WORDS_WIDTH << 8;
  }
  s = &menu->words;
  x = -menu->qRun >> 8;
  TIME(0x08019280, 0x0801928A, 0x080192B9u, IW);
  TIME(0x080192B8, 0x080192BE, x < 240 ? 0x080192A9u : 0x080192C1u);
  while (x < 240) {
    s->x = x;
    x += WORDS_WIDTH;
    TIME(0x080192A8, 0x080192B6, 0x08004159u, IW);
    DisplaySprite(s);
    TIME(0x080192B8, 0x080192BE, x < 240 ? 0x080192A9u : 0x080192C1u);
  }
  TIME(0x080192C0, 0x080192C4, 0x080192C7u);

  for (i = 0; i < 3; i++) {
    s = &menu->lines[i];
    TIME(0x080192C6, 0x080192CA, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x080192CC, 0x080192D0, 0x08004159u);
    DisplaySprite(s);
    TIME(0x080192D2, 0x080192D8, i + 1 < 3 ? 0x080192C7u : 0x080192DBu);
  }
  TIME(0x080192DA, 0x080192DC, 0x080192DFu);

  s = &menu->band;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    TIME(0x080192DE, 0x080192E6, 0x08004159u, IW);
    DisplaySprite(s);
    TIME(0x080192E8, 0x080192EC, i + 1 < 8 ? 0x080192DFu : 0x080192EFu);
  }
  TIME(0x080192EE, 0x080192FA, BACK);
}

/** Task_8019348, 0x080192FC: the second menu's screen, each player's line in it, its own second background and the
 *  window between the two teams' halves. */
void Task_8019348(void) {
  struct Sprite *s;
  u8 *vram = (u8 *)OBJ_VRAM0;

  struct TeamMenu *menu = TASK_DATA(gCurTask);

#ifdef MATCHING
  {
    u32 id = SIO_ID();
    register u32 line asm("r1") = 1;
    line &= id;
    menu->line = line;
  }
#else
  menu->line = SIO_ID() & 1;
#endif;
  menu->picked = 0;
  s = &menu->words;
  s->x = 0;
  s->y = 25;
  s->graphics.dest = vram;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  menu->words.variant = 3;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  menu->words.prevVariant = 0xFF;
  menu->words.animSpeed = SPRITE_ANIM_SPEED_1;
  menu->words.palId = 0;
  s->frameFlags = 0;
  TIME(0x080192FC, 0x08019370, 0x080034CDu, IW, IW, 0x04000128u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  UpdateSpriteAnimation(s);
  vram += 0x400;

  s = &menu->band;
  s->x = 0;
  s->y = 0xE;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BLACK_RECT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08019372, 0x080193BE, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x180;

  s = &menu->lines[0];
  s->x = 0x2B;
  s->y = 0x3D;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  s->variant = 5;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080193C0, 0x0801940E, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x100;

  s = &menu->lines[1];
  s->x = 0x2B;
  s->y = 0x55;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  s->variant = 6;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08019410, 0x0801945C, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x100;

  s = &menu->lines[2];
  s->x = 43;
  s->y = 109;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  s->variant = 7;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801945E, 0x080194A6, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x100;

  s = &menu->lines[3];
  s->x = 0x2B;
  s->y = 0x85;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  s->variant = 8;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080194A8, 0x080194F0, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x100;

  s = &menu->pointer;
  s->x = 0x4B;
  s->y = 0x35;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ARROW;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x080194F2, 0x08019538, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  vram += 0x80;

  s = &menu->versus;
  s->x = 0x67;
  s->y = 0x61;
  s->graphics.dest = vram;
  s->oamFlags = 0x400;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TEAM_WORDS;
  s->variant = 4;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x0801953A, 0x08019580, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  gRepeatedKeys = 0;
  gPressedKeys = 0;
  gInput = 0;

  gBgCntRegs[2] = 0x1F05;
  gBgScrollRegs[2][0] = gBgScrollRegs[1][0];
  gBgScrollRegs[2][1] = gBgScrollRegs[1][1];
  menu->qBgX = gBgScrollRegs[1][0];
  menu->qBgY = gBgScrollRegs[1][1];
  menu->qBg2X = gBgScrollRegs[1][0];
  menu->qBg2Y = gBgScrollRegs[1][1];

  gDispCnt |= 0x2400;
  gWinRegs[4] = 0x3D;
  gWinRegs[5] = 0x3B;
  gBldRegs.bldCnt = 0x3F46;

  gCurTask->main = CODE(Task_80196FC);
  TIME(0x08019582, 0x080195E4, 0x08099845u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW);
  TIME(0x08099844, 0x08099844, 0x080196B9u);
  Task_80196FC();
  TIME(0x080195E6, 0x080195F2, BACK);
}

/** Task_80196FC, 0x080196B8: the second menu. Each player goes to one of the two teams, their line and pointer on that
 *  side, and once all have picked, with somebody in each, the courses open. */
void Task_80196FC(void) {
  bool32 ready = TRUE;
  u8 inTeam[2] = { 0 };
  struct TeamMenu *menu = TASK_DATA(gCurTask);
  struct Sprite *s, *band;
  s32 high, last;
  union SioPacket *packet;
  s32 i;
  u32 id;
  s32 dx, dy;
  s16 x;
  u8 players;

  TIME(0x080196B8, 0x080196D0, 0x0809B325u);
  TIME_MEMSET(TRUE, sizeof(inTeam));
  TIME(0x080196D2, 0x080196E8, menu->picked != 0 ? 0x0801973Fu : 0x080196EBu, IW, IW, IW);
  if (menu->picked == 0) {
    TIME(0x080196EA, 0x080196F8, !(gRepeatedKeys & DPAD_RIGHT) ? 0x08019725u : 0x080196FBu, IW);
    if (gRepeatedKeys & DPAD_RIGHT) {
      TIME(0x080196FA, 0x08019702, menu->line != 0 ? 0x0801970Bu : 0x08019705u, IW);
      if (menu->line == 0) {
        TIME(0x08019704, 0x08019708, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      }
      menu->line = 1;
      TIME(0x0801970A, 0x08019710, 0x0801973Fu, IW, IW);
    } else if (gRepeatedKeys & DPAD_LEFT) {
      TIME(0x08019724, 0x0801972A, 0x0801972Du);
      TIME(0x0801972C, 0x08019734, menu->line != 1 ? 0x0801973Du : 0x08019737u, IW);
      if (menu->line == 1) {
        TIME(0x08019736, 0x0801973A, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      }
      menu->line = 0;
      TIME(0x0801973C, 0x0801973C, 0x0801973Fu, IW);
    }
#ifndef MATCHING
    else TIME(0x08019724, 0x0801972A, 0x0801973Fu);
#endif
  }

  TIME(0x0801973E, 0x08019746, gGameMode <= 1 ? 0x080197C7u : 0x08019749u, IW);
  if (gGameMode > 1) {
    TIME_LINK_TO(0x08019748, 0x08019752, 0x080197B0, 0x080197C4, 0x080197C6);
    for (id = 0; id < MAX_PLAYERS && (gMultiplayerConnections >> id) & 1; id++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSED_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }
  }

#ifndef MATCHING
  TIME(0x080197C6, 0x080197D0, !(gMultiplayerConnections & 1) ? 0x080198AFu : 0x080197D3u, IW);
  if (gMultiplayerConnections & 1) TIME(0x080197D2, 0x080197DC, 0x080197DFu);
#endif
  for (i = 0; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
    packet = &gSioRecv[i];
    TIME(0x080197DE, 0x080197F0, (u32)(u16)(packet->menu.kind - PACKET_TEAM_CHOOSING) > PACKET_TEAM_CHOSEN -
         PACKET_TEAM_CHOOSING ? 0x0801988Du : 0x080197F3u, IW);
    if ((u32)(u16)(packet->menu.kind - PACKET_TEAM_CHOOSING) <= PACKET_TEAM_CHOSEN - PACKET_TEAM_CHOOSING) {
      TIME(0x080197F2, 0x080197F4, packet->menu.kind == PACKET_TEAM_CHOSEN ? 0x0801986Bu : 0x080197F7u);
      if (packet->menu.kind != PACKET_TEAM_CHOSEN) {
        s = &menu->lines[i];
        s->x = packet->menu.value * 128 + 43;
        TIME(0x080197F6, 0x08019806, 0x08004159u, IW, IW);
        DisplaySprite(s);

        s = &menu->pointer;
        s->y = gUnknown_080B848C[i];
        s->x = packet->menu.value * 94 + 75;
        TIME(0x08019808, 0x08019824, packet->menu.value != 0 ? 0x08019849u : 0x08019827u, ROM, IW, IW, 0x5E, IW, IW);
        if (packet->menu.value == 0) {
          TIME(0x08019826, 0x0801983A, 0x0801985Fu, IW, IW, IW, IW);
          s->frameFlags &= ~SPRITE_FLIP_X;
          gMultiplayerConnections &= ~(0x10 << i);
          ONE_MORE_STEP();
        } else {
          TIME(0x08019848, 0x0801985C, 0x0801985Fu, IW, IW, IW, IW);
          s->frameFlags |= SPRITE_FLIP_X;
          gMultiplayerConnections |= 0x10 << i;
        }
        TIME(0x0801985E, 0x08019862, 0x08004159u);
        DisplaySprite(s);
        TIME(0x08019864, 0x08019868, 0x08019891u);
        ready = FALSE;
      } else {
        s = &menu->lines[i];
        TIME(0x0801986A, 0x08019872, 0x08004159u);
        DisplaySprite(s);
        TIME(0x08019874, 0x0801987A, s->x != 43 ? 0x08019885u : 0x0801987Du, IW);
        if (s->x == 43) {
          TIME(0x0801987C, 0x08019882, 0x08019891u, IW, IW);
          inTeam[0]++;
        } else {
          TIME(0x08019884, 0x0801988A, 0x08019891u, IW, IW);
          inTeam[1]++;
        }
      }
    } else {
      TIME(0x0801988C, 0x0801988E, 0x08019891u);
      ready = FALSE;
    }
#ifndef MATCHING
    TIME(0x08019890, 0x0801989E, i + 1 >= MAX_PLAYERS ? 0x080198AFu : 0x080198A1u);
    if (i + 1 < MAX_PLAYERS) TIME(0x080198A0, 0x080198AC, (gMultiplayerConnections >> (i + 1)) & 1 ? 0x080197DFu :
                                  0x080198AFu, IW);
#endif
  }
  players = i;
  TIME(0x080198AE, 0x080198B8, !ready ? 0x0801990Fu : 0x080198BBu);

  if (ready) {
#ifndef MATCHING
    TIME(0x080198BA, 0x080198C0, inTeam[0] == 0 ? 0x080198CBu : 0x080198C3u, IW);
    if (inTeam[0] != 0) TIME(0x080198C2, 0x080198C8, inTeam[1] != 0 ? 0x080198D9u : 0x080198CBu, IW);
#endif
    if (inTeam[0] == 0 || inTeam[1] == 0) {
      TIME(0x080198CA, 0x080198D2, 0x0801990Fu, IW);
      menu->picked = 0;
    } else {
      TIME(0x080198D8, 0x080198DE, 0x08001621u, IW);
      TaskDestroy(gCurTask);
      gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
      TIME(0x080198E0, 0x080198F2, gGameMode != GAME_MODE_TEAM_RACE ? 0x08019909u : 0x080198F5u, IW, IW, IW);
      if (gGameMode == GAME_MODE_TEAM_RACE) {
        TIME(0x080198F4, 0x080198F8, 0x08061915u);
        CreateCourseSelect(0);
        TIME(0x080198FA, 0x080198FA, 0x08019BA7u);
      } else {
        TIME(0x08019908, 0x0801990A, 0x08062F5Du);
        sub_8062F90();
        TIME(0x0801990C, 0x0801990C, 0x08019BA7u);
      }
      TIME(0x08019BA6, 0x08019BB4, BACK);
      return;
    }
  }

  // the window's edge between the two teams, a band that leans one way and then the other, copied down the screen
  TIME(0x0801990E, 0x08019920, 0x080053F1u);
  sub_80064A8(0, 116, 0, 124, 8, 240);
  TIME(0x08019922, 0x08019932, 0x080053F1u);
  sub_80064A8(0, 124, 8, 116, 16, 240);
#ifdef MATCHING
  {
    register vu32 *dma asm("r2") = (vu32 *)DMA_CHANNEL(3);
    register u8 *lines asm("r4") = (u8 *)gBgOffsetsHBlankPrimary;
    IN_USE(dma);
    IN_USE(lines);
    {
      s32 size = gHBlankCopySize;
      register u8 *to asm("r1") = (u8 *)((size << 4) + (u32)lines);
      u32 control = 0x84000000;
      s32 step = size << 4;
      IN_USE(size);
      IN_USE(step);
      IN_USE(control);

      for (i = 0; i <= 128; i += 16) {
        dma[0] = (u32)lines;
        dma[1] = (u32)to;
        dma[2] = (size << 4) / 4 | control;
        dma[2];
        to += step;
      }
    }
  }
#else
  TIME(0x08019934, 0x08019948, 0x0801994Bu, IW, IW);
  for (i = 16; i < 160; i += 16) {
    DMA3_COPY32(gBgOffsetsHBlankPrimary, (u8 *)gBgOffsetsHBlankPrimary + gHBlankCopySize * i, gHBlankCopySize * 16);
    TIME(0x0801994A, 0x0801995E, i + 16 < 160 ? 0x0801994Bu : 0x08019961u, DMA3);
  }
#endif

  menu->bgAngle = (menu->bgAngle + 1) & 0x3FF;
  dx = ((menu->qBgSpeed * (COS(menu->bgAngle) >> 6)) << 8) >> 16;
  dy = ((menu->qBgSpeed * (SIN(menu->bgAngle) >> 6)) << 8) >> 16;
  menu->qBgX += dx;
  menu->qBgY += dy;
  menu->qBg2X -= dx;
  menu->qBg2Y -= dy;
  gBgScrollRegs[1][0] = (s16)menu->qBgX >> 8;
  gBgScrollRegs[1][1] = (s16)menu->qBgY >> 8;
  gBgScrollRegs[2][0] = (s16)menu->qBg2X >> 8;
  gBgScrollRegs[2][1] = (s16)menu->qBg2Y >> 8;

  TIME(0x08019960, 0x08019A00, !(gPressedKeys & B_BUTTON) ? 0x08019A11u : 0x08019A03u, IW, IW, IW, IW, ROM,
       (u32)(s32)menu->qBgSpeed, ROM, (u32)(s32)menu->qBgSpeed, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW);
  if (gPressedKeys & B_BUTTON) {
    TIME(0x08019A02, 0x08019A06, 0x080977E5u);
    m4aSongNumStart(SE_RETURN);
    menu->picked = 0;
    TIME(0x08019A08, 0x08019A0E, 0x08019A11u, IW);
  }
#ifndef MATCHING
  {
    bool32 picks = FALSE;

    TIME(0x08019A10, 0x08019A1A, gInput & DPAD_SIDEWAYS ? 0x08019A4Du : 0x08019A1Du, IW);
    if (!(gInput & DPAD_SIDEWAYS)) {
      TIME(0x08019A1C, 0x08019A24, !(gPressedKeys & A_BUTTON) ? 0x08019A4Du : 0x08019A27u, IW);
      if (gPressedKeys & A_BUTTON) {
        TIME(0x08019A26, 0x08019A2E, menu->line != 0 ? 0x08019A3Du : 0x08019A31u, IW);
        if (menu->line == 0) {
          picks = players - 1 != inTeam[0];
          TIME(0x08019A30, 0x08019A3A, picks ? 0x08019A57u : 0x08019A3Du, IW);
        }
        if (!picks) {
          TIME(0x08019A3C, 0x08019A3E, menu->line != 1 ? 0x08019A4Du : 0x08019A41u);
          if (menu->line == 1) {
            picks = players - 1 != inTeam[1];
            TIME(0x08019A40, 0x08019A4A, picks ? 0x08019A57u : 0x08019A4Du, IW);
          }
        }
      }
    }
    if (!picks) TIME(0x08019A4C, 0x08019A54, menu->picked == 0 ? 0x08019AF1u : 0x08019A57u, IW);
  }
#endif

  // a team can't take everybody: the last player to pick has to leave somebody in the other
  if ((!(gInput & DPAD_SIDEWAYS) && (gPressedKeys & A_BUTTON)
       && ((menu->line == 0 && players - 1 != inTeam[0]) || (menu->line == 1 && players - 1 != inTeam[1])))
      || menu->picked != 0) {
    TIME(0x08019A56, 0x08019A5E, menu->picked != 0 ? 0x08019A67u : 0x08019A61u, IW);
    if (menu->picked == 0) {
      TIME(0x08019A60, 0x08019A64, 0x080977E5u);
      m4aSongNumStart(SE_SELECT);
    }
    TIME(0x08019A66, 0x08019A78, 0x08019AFFu, IW, IW, IW, IW);
    packet = &gSioSend;
    packet->menu.kind = PACKET_TEAM_CHOSEN;
    packet->menu.value = menu->line;
    menu->picked = 1;
  } else {
    packet = &gSioSend;
    packet->menu.kind = PACKET_TEAM_CHOOSING;
    packet->menu.value = menu->line;
    TIME(0x08019AF0, 0x08019AFC, 0x08019AFFu, IW, IW, IW);
  }
#ifndef MATCHING
  TIME(0x08019AFE, 0x08019B0C, !(gMultiplayerConnections & 1) ? 0x08019B3Bu : 0x08019B0Fu, IW);
  if (gMultiplayerConnections & 1) TIME(0x08019B0E, 0x08019B0E, 0x08019B11u);
#endif

  for (i = 0; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
    ONE_MORE_STEP();
    ONE_MORE_STEP();
    TIME(0x08019B10, 0x08019B1A, SIO_ID() == i ? 0x08019B27u : 0x08019B1Du, 0x04000128u);
    if (SIO_ID() != i) {
      packet = &gSioRecv[i];
      TIME(0x08019B1C, 0x08019B24, packet->menu.kind > PACKET_TEAM_CHOSEN ? 0x08019AB5u : 0x08019B27u, IW);
      if (packet->menu.kind > PACKET_TEAM_CHOSEN) {
        TasksDestroyInPriorityRange(0, 0xFFFF);
        gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
        gBgSpritesCount = 0;
        gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
        LinkCommunicationError();
        return;
      }
    }
#ifndef MATCHING
    TIME(0x08019B26, 0x08019B2C, i + 1 >= MAX_PLAYERS ? 0x08019B3Bu : 0x08019B2Fu);
    if (i + 1 < MAX_PLAYERS) TIME(0x08019B2E, 0x08019B38, (gMultiplayerConnections >> (i + 1)) & 1 ? 0x08019B11u :
                                  0x08019B3Bu, IW);
#endif
  }

  s = &menu->words;
  menu->qRun += 0x80;
  TIME(0x08019B3A, 0x08019B52, menu->qRun <= TEAM_WORDS_WIDTH << 8 ? 0x08019B5Bu : 0x08019B55u, IW, IW);
  if (menu->qRun > TEAM_WORDS_WIDTH << 8) {
    TIME(0x08019B54, 0x08019B58, 0x08019B5Bu, IW);
    menu->qRun -= TEAM_WORDS_WIDTH << 8;
  }
  x = -menu->qRun >> 8;
  IN_USE(x);
  high = x << 16;
  last = high >> 16;
  band = &menu->band;
  TIME(0x08019B5A, 0x08019B6C, last >= 240 ? 0x08019B87u : 0x08019B6Fu, IW);
  if (last < 240) {
    do {
      s->x = x;
      x = (high + (TEAM_WORDS_WIDTH << 16)) >> 16;
      TIME(0x08019B6E, 0x08019B7C, 0x08004159u, IW);
      DisplaySprite(s);
      high = x << 16;
      TIME(0x08019B7E, 0x08019B84, high >> 16 < 240 ? 0x08019B6Fu : 0x08019B87u);
    } while (high >> 16 < 240);
  }

  s = &menu->versus;
  TIME(0x08019B86, 0x08019B90, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08019B92, 0x08019B94, 0x08019B97u);

  s = band;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    TIME(0x08019B96, 0x08019B9E, 0x08004159u, IW);
    DisplaySprite(s);
    TIME(0x08019BA0, 0x08019BA4, i + 1 < 8 ? 0x08019B97u : 0x08019BA7u);
  }
  TIME(0x08019BA6, 0x08019BB4, BACK);
}

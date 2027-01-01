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
  DrawBackground(bg);

  m4aSongNumStartOrChange(3);

  gRepeatedKeys = 0;
  gPressedKeys = 0;
  gInput = 0;
  gWinRegs[5] = 0x3F;
  gBldRegs.bldCnt = 0x3F46;
  gBldRegs.bldAlpha = 0xA10;
  gWinRegs[2] = 0xA0;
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

  menu->frames++;
  if (gGameMode > 1) {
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
  if (kind == PACKET_CHOOSING) {
    if (menu->line != recv->menu.value) {
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      if (!(gMultiSioStatusFlags & SIO_PARENT)) {
        menu->line = recv->menu.value;
      }
    }
  } else if (kind == PACKET_CHOSEN) {
    ready = TRUE;
    if (gMultiSioStatusFlags & SIO_PARENT) {
      for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
        if (gSioRecv[i].menu.kind < PACKET_CHOSEN) {
          ready = FALSE;
        }
      }
    } else {
      register union SioPacket *out IN_R4 = &gSioSend;
      out->menu.kind = kind;
    }

    if (ready) {
      if (menu->line != recv->menu.value) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        menu->line = recv->menu.value;
      }
      m4aSongNumStart(SE_SELECT);

      if (menu->line == 0) {
        if (gGameMode == GAME_MODE_RACE) {
          gGameMode = GAME_MODE_TEAM_RACE;
        } else {
          gGameMode = GAME_MODE_TEAM_CHAO_HUNT;
        }
        gCurTask->main = CODE(Task_8019348);
        return;
      }

      if (gGameMode == GAME_MODE_RACE) {
        gGameMode = GAME_MODE_RACE;
      } else {
        gGameMode = GAME_MODE_CHAO_HUNT;
      }
      TaskDestroy(gCurTask);
      if (gGameMode == GAME_MODE_RACE) {
        CreateCourseSelect(0);
      } else {
        sub_8062F90();
      }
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

  if (gMultiSioStatusFlags & SIO_PARENT) {
    bool32 all = TRUE;
    union SioPacket *send = &gSioSend;

    send->menu.kind = PACKET_CHOOSING;
    R6_R12_TAKEN();
    if (menu->picked == 0) {
      if (gInput & DPAD_RIGHT) {
        menu->line = 1;
      } else if (gInput & DPAD_LEFT) {
        menu->line = 0;
      }
    }
    send->menu.value = menu->line;

    for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
      if (gSioRecv[i].menu.kind < PACKET_CHOOSING) {
        all = FALSE;
      }
    }
    if ((all && (gPressedKeys & A_BUTTON)) || menu->picked != 0) {
      send->menu.kind = PACKET_CHOSEN;
      send->menu.value = menu->line;
      menu->picked = 1;
    }
  } else {
    register union SioPacket *out IN_R4 = &gSioSend;
    out->menu.kind = PACKET_CHOOSING;
    s = &menu->wait;
    IN_USE(out);
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  s = &menu->lines[2];
  s->x = menu->line * 131 + 25;
  menu->qBgSpeed += 16;
  if (menu->qBgSpeed > BG_SPEED_MAX) {
    menu->qBgSpeed = BG_SPEED_MAX;
  }
  if (menu->line == 0) {
    menu->bgAngle = (menu->bgAngle + 1) & 0x3FF;
  } else {
    menu->bgAngle = (menu->bgAngle - 1) & 0x3FF;
  }

  menu->qBgSpeedX = (menu->qBgSpeed * (COS(menu->bgAngle) >> 6)) >> 8;
  menu->qBgSpeedY = (menu->qBgSpeed * (SIN(menu->bgAngle) >> 6)) >> 8;
  menu->qBgX += menu->qBgSpeedX;
  menu->qBgY += menu->qBgSpeedY;
  gBgScrollRegs[1][0] = (s16)menu->qBgX >> 8;
  gBgScrollRegs[1][1] = (s16)menu->qBgY >> 8;

  menu->qRun += 0x80;
  if (menu->qRun > WORDS_WIDTH << 8) {
    menu->qRun -= WORDS_WIDTH << 8;
  }
  s = &menu->words;
  x = -menu->qRun >> 8;
  while (x < 240) {
    s->x = x;
    x += WORDS_WIDTH;
    DisplaySprite(s);
  }

  for (i = 0; i < 3; i++) {
    s = &menu->lines[i];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  s = &menu->band;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }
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
  Task_80196FC();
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

  if (menu->picked == 0) {
    if (gRepeatedKeys & DPAD_RIGHT) {
      if (menu->line == 0) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      }
      menu->line = 1;
    } else if (gRepeatedKeys & DPAD_LEFT) {
      if (menu->line == 1) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      }
      menu->line = 0;
    }
  }

  if (gGameMode > 1) {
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

  for (i = 0; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
    packet = &gSioRecv[i];
    if ((u32)(u16)(packet->menu.kind - PACKET_TEAM_CHOOSING) <= PACKET_TEAM_CHOSEN - PACKET_TEAM_CHOOSING) {
      if (packet->menu.kind != PACKET_TEAM_CHOSEN) {
        s = &menu->lines[i];
        s->x = packet->menu.value * 128 + 43;
        DisplaySprite(s);

        s = &menu->pointer;
        s->y = gUnknown_080B848C[i];
        s->x = packet->menu.value * 94 + 75;
        if (packet->menu.value == 0) {
          s->frameFlags &= ~SPRITE_FLIP_X;
          gMultiplayerConnections &= ~(0x10 << i);
          ONE_MORE_STEP();
        } else {
          s->frameFlags |= SPRITE_FLIP_X;
          gMultiplayerConnections |= 0x10 << i;
        }
        DisplaySprite(s);
        ready = FALSE;
      } else {
        s = &menu->lines[i];
        DisplaySprite(s);
        if (s->x == 43) {
          inTeam[0]++;
        } else {
          inTeam[1]++;
        }
      }
    } else {
      ready = FALSE;
    }
  }
  players = i;

  if (ready) {
    if (inTeam[0] == 0 || inTeam[1] == 0) {
      menu->picked = 0;
    } else {
      TaskDestroy(gCurTask);
      gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
      if (gGameMode == GAME_MODE_TEAM_RACE) {
        CreateCourseSelect(0);
      } else {
        sub_8062F90();
      }
      return;
    }
  }

  // the window's edge between the two teams, a band that leans one way and then the other, copied down the screen
  sub_80064A8(0, 116, 0, 124, 8, 240);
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
  for (i = 16; i < 160; i += 16) {
    DMA3_COPY32(gBgOffsetsHBlankPrimary, (u8 *)gBgOffsetsHBlankPrimary + gHBlankCopySize * i, gHBlankCopySize * 16);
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

  if (gPressedKeys & B_BUTTON) {
    m4aSongNumStart(SE_RETURN);
    menu->picked = 0;
  }

  // a team can't take everybody: the last player to pick has to leave somebody in the other
  if ((!(gInput & DPAD_SIDEWAYS) && (gPressedKeys & A_BUTTON)
       && ((menu->line == 0 && players - 1 != inTeam[0]) || (menu->line == 1 && players - 1 != inTeam[1])))
      || menu->picked != 0) {
    if (menu->picked == 0) {
      m4aSongNumStart(SE_SELECT);
    }
    packet = &gSioSend;
    packet->menu.kind = PACKET_TEAM_CHOSEN;
    packet->menu.value = menu->line;
    menu->picked = 1;
  } else {
    packet = &gSioSend;
    packet->menu.kind = PACKET_TEAM_CHOOSING;
    packet->menu.value = menu->line;
  }

  for (i = 0; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
    ONE_MORE_STEP();
    ONE_MORE_STEP();
    if (SIO_ID() != i) {
      packet = &gSioRecv[i];
      if (packet->menu.kind > PACKET_TEAM_CHOSEN) {
        TasksDestroyInPriorityRange(0, 0xFFFF);
        gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
        gBgSpritesCount = 0;
        gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
        LinkCommunicationError();
        return;
      }
    }
  }

  s = &menu->words;
  menu->qRun += 0x80;
  if (menu->qRun > TEAM_WORDS_WIDTH << 8) {
    menu->qRun -= TEAM_WORDS_WIDTH << 8;
  }
  x = -menu->qRun >> 8;
  IN_USE(x);
  high = x << 16;
  last = high >> 16;
  band = &menu->band;
  if (last < 240) {
    do {
      s->x = x;
      x = (high + (TEAM_WORDS_WIDTH << 16)) >> 16;
      DisplaySprite(s);
      high = x << 16;
    } while (high >> 16 < 240);
  }

  s = &menu->versus;
  DisplaySprite(s);

  s = band;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }
}

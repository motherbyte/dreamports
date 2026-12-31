// The results of the game played over one cartridge, collecting rings: the players in order with the rings each got,
// then the rounds each has won, until the first console opens the next round. And what ends any linked game: the
// link's error.
#include "background.h"
#include "bg_triangles.h"
#include "core.h"
#include "dma.h"
#include "multiplayer.h"
#include "multiplayer_twins.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern struct MP2KPlayerState gMPlayInfo_SE3;
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayAllStop(void);
void m4aSoundVSyncOn(void);

void LinkCommunicationError(void);
void CreateMultiplayerSinglePakResultsScreen(u32 mode);
void Task_RingResultsOpen(void);
void Task_RingResultsWait(void);
void Task_RingResultsFade(void);
void Task_RingResultsEnd(void);
void Task_RingResultsMusicEnds(void);
void RingResultsDraw(void);
void OnePakStartRound(void);

#define OUTCOME_LINK_ERROR 1
#define GAME_MODE_COLLECT_RINGS 6
#define SIO_ALL_CONNECTED (SIO_CONNECTED(0) | SIO_CONNECTED(1) | SIO_CONNECTED(2) | SIO_CONNECTED(3))
/** How many frames in a row a console can miss before the game says the link is broken. */
#define MAX_MISSED_FRAMES 180
#define MUS_VS_SCORE_OVERVIEW 52
#define MUS_VS_RESULT 54
#define UI_JAPANESE 0
#define NUM_DIGITS 10
#define NUM_PLACES 3
// a word's tiles, in bytes
#define WORD_SIZE 0x1C0
#define ANIM_PRESS_START 888
#define ANIM_PRESS_START_JP 891
#define ANIM_RINGS 894
#define ANIM_RINGS_JP 898
#define TILEMAP_RINGS 4
#define TILEMAP_WORDS 5
// where the one cartridge's game keeps its own maps in the work memory
#define RING_MAPS 0x02033000

#define CPU_FAST_COPY(src, dest, size) CpuFastSet(src, dest, ((size) / 4 & 0x1FFFFF))

// how far down the screen a player finished, from 0
#define RANK(id) ((s8)gMultiplayerRanks[id])

// a block of tiles' place in the video memory
#define TILES_AT(n)    \
  ({                   \
    s32 block = (n);   \
    block << 14;       \
  })

/** The consoles not heard from counted, and the link's error once one has been missing for three seconds. */
#define CHECK_LINK()                                                                \
  ({                                                                                \
    if (gGameMode > 1) {                                                            \
      u32 i;                                                                        \
      for (i = 0; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {     \
        if (!(gMultiSioStatusFlags & SIO_RECEIVED(i))) {                            \
          if (gMultiplayerMissingHeartbeats[i]++ > MAX_MISSED_FRAMES) {             \
            TasksDestroyInPriorityRange(0, 0xFFFF);                                 \
            gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;               \
            gBgSpritesCount = 0;                                                    \
            gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;                  \
            LinkCommunicationError();                                               \
            return;                                                                 \
          }                                                                         \
        } else {                                                                    \
          gMultiplayerMissingHeartbeats[i] = 0;                                     \
        }                                                                           \
      }                                                                             \
    }                                                                               \
  })

#define INIT_SPRITE(s, vram, animation, picture, atX, atY, order, palette, flags)   \
  s->x = (atX);                                                                     \
  s->y = (atY);                                                                     \
  s->graphics.dest = (vram);                                                        \
  s->oamFlags = (order);                                                            \
  s->graphics.size = 0;                                                             \
  s->graphics.anim = (animation);                                                   \
  s->variant = (picture);                                                           \
  s->animCursor = 0;                                                                \
  s->qAnimDelay = 0;                                                                \
  s->prevVariant = -1;                                                              \
  s->animSpeed = SPRITE_ANIM_SPEED_1;                                               \
  s->palId = (palette);                                                             \
  s->frameFlags = (flags);                                                          \
  UpdateSpriteAnimation(s);

/** A player's character, a sprite with room for a second box. */
struct RingResultsCharacter {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[8];
};

/** The screen's task: its backgrounds, the characters, the digits, the word after the rounds won, the words won, lost
 *  and draw, the sign to press Start, the frames so far, which of the two screens it is, whether the first console has
 *  pressed Start, and the number the next round's chance starts from. */
struct RingResults {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Background bgWords;
  /* 0x080 */ struct RingResultsCharacter characters[MAX_PLAYERS];
  /* 0x160 */ struct Sprite digits[NUM_DIGITS];
  /* 0x340 */ struct Sprite wins;
  /* 0x370 */ struct Sprite places[NUM_PLACES];
  /* 0x400 */ struct Sprite pressStart;
  /* 0x430 */ u16 timer;
  /* 0x432 */ u16 unk432;
  /* 0x434 */ u32 mode;
  /* 0x438 */ u8 leaving;
  /* 0x439 */ u8 filler439[3];
  /* 0x43C */ u32 seed;
};

extern const u16 gPlayerCharacterIdleAnims[];
/** The rounds each player has won. */
extern u8 gUnknown_0300500C[MAX_PLAYERS];
/** The maps and the tiles the one cartridge's game sends to every console. */
extern const u8 gUnknown_087DD52C[];
extern const u8 gUnknown_087D1D9C[];

/** LinkCommunicationError, 0x0801A6E4: the link broken: the sound, the link and its tasks stopped, and the screen that says
 *  so opened. */
void LinkCommunicationError(void) {
  m4aMPlayAllStop();
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  gDispCnt = DISPCNT_OBJ_1D_MAP;
  gMultiSioEnabled = FALSE;
  MultiSioStop();
  MultiSioInit(0);

  gTilemapsRef = gTilemaps;
  gRefSpriteTables = gSpriteTables;
  gMultiplayerMissingHeartbeats[0] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[3] = 0;
  CreateMultipackOutcomeScreen(OUTCOME_LINK_ERROR);
}

/** CreateMultiplayerSinglePakResultsScreen, 0x0801A750: the screen and its task, black at first: the round's results, or
 *  the rounds each player has won with `mode` 0. */
void CreateMultiplayerSinglePakResultsScreen(u32 mode) {
  struct Sprite *s;
  u32 i;
  struct RingResults *results;

  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  gWinRegs[4] = 0;
  gWinRegs[5] = 0;
  gWinRegs[0] = 0;
  gWinRegs[2] = 0;
  gWinRegs[1] = 0;
  gWinRegs[3] = 0;
  gStageFlags = 0;
  gMultiSioEnabled = TRUE;
  gFlags &= ~FLAGS_UPDATE_WITH_CPU_SET;
  m4aSoundVSyncOn();
  gGameMode = GAME_MODE_COLLECT_RINGS;
  gFlags &= ~FLAGS_8000;
  CPU_FAST_COPY(gUnknown_087DD52C, (void *)VRAM, 0x8000);
  CPU_FAST_COPY(gUnknown_087D1D9C, (void *)RING_MAPS, 0x40000 - 0x33000);

  gTilemapsRef = *(const struct MapHeader *const **)RING_MAPS;

  gDispCnt = DISPCNT_OBJ_1D_MAP;
  gBgCntRegs[3] = 0x5E0B;
  gBgCntRegs[2] = 0x1C0C;
  gBgSprites_Unknown1[2] = 0x7F;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = 0xFF;
  gBgSprites_Unknown2[2][3] = 0x20;
  gBgSprites_Unknown1[3] = -1;
  gBgSprites_Unknown2[3][0] = 0;
  gBgSprites_Unknown2[3][1] = 0;
  gBgSprites_Unknown2[3][2] = -1;
  gBgSprites_Unknown2[3][3] = 0x40;
  DMA3_FILL32(0, VRAM + 0x9FE0, 0x40);
  DMA3_FILL32(0, VRAM + 0xFE0 + TILES_AT(3), 0x40);

  results = TASK_DATA(TaskCreate(CODE(Task_RingResultsOpen), sizeof(struct RingResults), 0x2000, 0, NULL));
  results->mode = mode;
  results->timer = 0;
  results->leaving = 0;
  results->seed = gLoadedSaveGame.unk4 + gFrameCount;

  {
    struct Background *bg = &results->bg;
    bg->graphics.dest = (void *)(VRAM + 0x8000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 0xF000);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TILEMAP_RINGS;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 30;
    bg->targetTilesY = 25;
    bg->paletteOffset = 0;
    bg->flags = 3;
    DrawBackground(bg);
  }

  for (i = 0; i < MAX_PLAYERS; i++) {
    s = &results->characters[i].s;

    INIT_SPRITE(s, (void *)(OBJ_VRAM0 + (i << 11)), gPlayerCharacterIdleAnims[i], 0, 120, 0x14 + (i * 0x28), SPRITE_OAM_ORDER(16), 0, 0x1000);
  }

  for (i = 0; i < NUM_DIGITS; i++) {
    void *vram = (void *)(OBJ_VRAM0 + 0x2000 + i * 0x80);
    u32 oamFlags = SPRITE_OAM_ORDER(4);

    s = &results->digits[i];
    INIT_SPRITE(s, vram, ANIM_RINGS, (i + 3), 0, 0, oamFlags, 0, 0x1000);
  }

  if (results->mode != 0) {
    for (i = 0; i < NUM_PLACES; i++) {
      s = &results->places[i];
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2500 + (i * WORD_SIZE));
      s->x = 0;
      s->y = 0;
      s->oamFlags = SPRITE_OAM_ORDER(4);
      s->graphics.size = 0;
      s->graphics.anim = ANIM_RINGS;
      s->variant = i;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = -1;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->frameFlags = 0x1000;
      UpdateSpriteAnimation(s);
    }
  } else {
    s = &results->wins;
    INIT_SPRITE(s, (void *)(OBJ_VRAM0 + 0x2500), ANIM_RINGS, 13, 0, 0, SPRITE_OAM_ORDER(4), 0, 0x1000);
  }

  if (results->mode != 0) {
    m4aSongNumStart(MUS_VS_RESULT);
  } else {
    m4aSongNumStart(MUS_VS_SCORE_OVERVIEW);
  }

  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldY = 0x10;
}

/** Task_RingResultsOpen, 0x0801AAF0: the players' strips slid in from both sides for four seconds, then the words drawn
 *  in the player's own language. */
void Task_RingResultsOpen(void) {
  u32 i;
  struct Sprite *s;
  struct RingResults *results;
  gDispCnt |= 0x1800;
  gMultiplayerConnections = ((gMultiSioStatusFlags & SIO_ALL_CONNECTED) >> 8);
  CHECK_LINK();

  gSioSend.menu.kind = 0x10;

  if ((gMultiSioStatusFlags & SIO_PARENT) == SIO_PARENT) {
    gSioSend.menu.unk3 = gLoadedSaveGame.uiLanguage;
  }

  results = TASK_DATA(gCurTask);
  while (0)
    ;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;

  if (++results->timer > 0xF0) {

    if (results->mode) {
      for (i = 0; i < 3; i++) {
        s = &results->places[i];
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2500 + (i * WORD_SIZE));
        s->x = 0;
        s->y = 0;
        s->oamFlags = SPRITE_OAM_ORDER(4);
        s->graphics.size = 0;

        switch (gLoadedSaveGame.uiLanguage) {
          case UI_JAPANESE:
            s->graphics.anim = ANIM_RINGS_JP;
            break;

          default:
            s->graphics.anim = ANIM_RINGS;
            break;
        }

        s->variant = i;
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED_1;
        s->palId = 0;
        s->frameFlags = 0x1000;
        UpdateSpriteAnimation(s);
      }
    }
    if (gMultiSioStatusFlags & SIO_PARENT) {
      s = &results->pressStart;
      s->x = 120;
      s->y = 80;

      if (results->mode) {
        s->graphics.dest = (u8 *)results->places[2].graphics.dest + WORD_SIZE;
      } else {
        s->graphics.dest = (u8 *)results->wins.graphics.dest + WORD_SIZE;
      }

      s->oamFlags = SPRITE_OAM_ORDER(0);
      s->graphics.size = 0;

      switch (gLoadedSaveGame.uiLanguage) {
        case UI_JAPANESE:
          s->graphics.anim = ANIM_PRESS_START_JP;
          break;
        default:
          s->graphics.anim = ANIM_PRESS_START;
          break;
      }
      s->variant = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = -1;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 10;
      s->frameFlags = 0;
      UpdateSpriteAnimation(s);
    }
    results->timer = 0;
    gCurTask->main = CODE(Task_RingResultsWait);
    Task_RingResultsWait();
  } else {

    results++;
    while (0)
      ;
    results--;

    for (i = 0; i < 4; i++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(i + 8))) {
        if (RANK(i) & 1) {
          sub_80078D4(3, i * 40, (i + 1) * 40, 240 - results->timer, 160 - i * 40);
        } else {
          sub_80078D4(3, i * 40, (i + 1) * 40, results->timer - 240, 160 - i * 40);
        }
      } else {
        if (RANK(i) & 1) {
          sub_80078D4(3, RANK(i) * 40, (RANK(i) + 1) * 40, 240 - results->timer,
          (i * 5 - RANK(i) * 5) * 8);
        } else {
          sub_80078D4(3, RANK(i) * 40, (RANK(i) + 1) * 40, results->timer - 240,
          (i * 5 - RANK(i) * 5) * 8);
        }
      }
    }
  }
}

/** Task_RingResultsWait, 0x0801AE58: the results shown until the first console presses Start, with every console here. */
void Task_RingResultsWait(void) {
  struct Background *background;
  u32 i;
  s32 val2 = 0;
  u8 val = FALSE;
  struct RingResults *results = TASK_DATA(gCurTask);
  union SioPacket *packet, *sent;

  gMultiplayerConnections = ((gMultiSioStatusFlags & SIO_ALL_CONNECTED) >> 8);
  packet = &gSioRecv[0];
  if (packet->menu.kind == 0x12) {
    gSelectedCharacter = 0;
    if (!results->mode) {
      background = &results->bgWords;
      background->graphics.dest = (void *)(VRAM + 0xC000);
      background->graphics.anim = 0;
      background->layoutVram = (u16 *)(VRAM + 0xE000);
      background->unk18 = 0;
      background->unk1A = 0;

      background->tilemapId = TILEMAP_WORDS;
      background->unk1E = 0;
      background->unk20 = gLoadedSaveGame.uiLanguage * 4;
      background->unk22 = 6;
      background->unk24 = 8;
      background->targetTilesX = 0x12;
      background->targetTilesY = 4;
      background->paletteOffset = 0;
      background->flags = 2;
      DrawBackground(background);
    }

    gDispCnt |= 0x400;
    results->timer = 0;
    if (results->mode) {
      gBldRegs.bldCnt = 0xFF;
      gCurTask->main = CODE(Task_RingResultsFade);
      Task_RingResultsFade();
    } else {
      gCurTask->main = CODE(Task_RingResultsMusicEnds);
      Task_RingResultsMusicEnds();
    }
  } else {
    RingResultsDraw();

    if (gMultiSioStatusFlags & SIO_PARENT) {
      DisplaySprite(&results->pressStart);
    }

    for (i = 0; i < 4 && ((gMultiplayerConnections >> i) & 1); i++) {
      if (!(SIO_RECEIVED(i) & gMultiSioStatusFlags)) {
        val = TRUE;
      } else {
        packet = &gSioRecv[i];
        if (i == SIO_ID() || packet->menu.kind == 0x10) {
          val2++;
        }
      }
    }
    sent = &gSioSend;
    sent->menu.kind = 0x10;
#ifdef MATCHING
    // the packet's address, which the original keeps in r5
    asm("" : : : "r2", "r3", "r4");
#endif
    if (gMultiSioStatusFlags & SIO_PARENT) {
      sent->menu.unk3 = gLoadedSaveGame.uiLanguage;
    }

    if ((gMultiSioStatusFlags & SIO_PARENT && gPressedKeys & START_BUTTON && !val && val2 > 1) || results->leaving) {
      results->leaving = 1;
      sent->menu.kind = 0x12;
    }
  }
}

/** Task_RingResultsFade, 0x0801B03C: the screen fading out. */
void Task_RingResultsFade(void) {
  struct RingResults *results = TASK_DATA(gCurTask);
  results->timer += 0x20;
  RingResultsDraw();

  if (results->timer > 4096) {
    results->timer = 4096;
    gBldRegs.bldY = 0x10;
    gCurTask->main = CODE(Task_RingResultsEnd);
  }

  gBldRegs.bldY = (results->timer >> 8);
}

/** Task_RingResultsEnd, 0x0801B088: black, each console says it is, and once all have the first sends the number their
 *  chance starts from: then the rounds won follow the results, and the next round follows them. */
void Task_RingResultsEnd(void) {
  union SioPacket *packet;
  struct RingResults *results = TASK_DATA(gCurTask);

  packet = &gSioRecv[0];

  if (packet->word.kind == 0x80) {
    u32 i;
    gUnknown_03005010 = packet->word.unk8;

    for (i = 0; i < 4; i++) {
      gMultiplayerCharacters[i] = 0;
      gMultiplayerRanks[i] = i;
    }

    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    if (results->mode) {
      TaskDestroy(gCurTask);
      CreateMultiplayerSinglePakResultsScreen(0);
    } else {
      TaskDestroy(gCurTask);
      gBldRegs.bldCnt = 0;
      gBldRegs.bldY = 0;
      OnePakStartRound();
    }
    return;
  }

  RingResultsDraw();
  packet = &gSioSend;
  packet->menu.kind = 0x51;
  packet->menu.value = 0;

  if ((gMultiSioStatusFlags & SIO_PARENT) == SIO_PARENT) {
    u8 i;
    for (i = 0; i < 4; i++) {
      if (((gMultiplayerConnections >> i) & 1)) {
        packet = &gSioRecv[i];
        if (packet->menu.kind != 0x51) {
          return;
        }
      }
    }
    packet = &gSioSend;
    packet->word.kind = 0x80;
    packet->word.unk8 = results->seed;
  }
}

/** RingResultsDraw, 0x0801B184: each player's strip, character and numbers, in the order they finished or, with the
 *  rounds won, in their own. */
void RingResultsDraw(void) {
  u32 i;

  struct Sprite *s;
  struct RingResults *results;

  CHECK_LINK();
  results = TASK_DATA(gCurTask);

  for (i = 0; i < 4; i++) {
    if (!(gMultiSioStatusFlags & SIO_RECEIVED(i + 8))) {
      if (RANK(i) & 0x1) {

        i++, i--;
      }
      sub_80078D4(3, i * 40, (i + 1) * 40, 0, 160 - i * 40);
    } else {
      union SioPacket *send_recv;
      sub_80078D4(3, RANK(i) * 40, (RANK(i) + 1) * 40, 0, i * 40 - RANK(i) * 40);
      send_recv = &gSioRecv[i];
      if ((i == SIO_ID()) || send_recv->menu.kind > 15) {
        if (results->mode) {
          u16 temp;

          s = &results->characters[i].s;
          s->x = 120;
          s->y = RANK(i) * 40 + 20;
          UpdateSpriteAnimation(s);
          DisplaySprite(s);

          s = &results->places[(s8)gMultiplayerCharacters[i]];
          s->x = 52;
          s->y = RANK(i) * 40 + 20;
          DisplaySprite(s);

          temp = Base10DigitsToHexNibbles(gUnknown_03004FE8[i]);
          s = &results->digits[(temp >> 8) & 0xF];

          if (s != &results->digits[0]) {
            s->x = 160;
            s->y = RANK(i) * 40 + 20;
            DisplaySprite(s);
          }

          s = &results->digits[(temp >> 4) & 0xF];

          if (s != &results->digits[0] || (temp > 0xFF)) {
            s->x = 171;
            s->y = RANK(i) * 40 + 20;
            DisplaySprite(s);
          }

          s = &results->digits[temp & 0xF];
          s->x = 182;
          s->y = RANK(i) * 40 + 20;
          DisplaySprite(s);
        } else {
          u16 temp;
          s = &results->characters[i].s;
          s->x = 120;
          s->y = i * 40 + 20;
          UpdateSpriteAnimation(s);
          DisplaySprite(s);

          if (gUnknown_0300500C[i] > 99) {
            temp = 99;
          } else {
            temp = Base10DigitsToHexNibbles(gUnknown_0300500C[i]);
          }

          s = &results->digits[(temp >> 4)];

          if (s != &results->digits[0]) {
            s->x = 160;
            s->y = i * 40 + 20;
            DisplaySprite(s);
          }
          s = &results->digits[temp & 0xF];
          s->x = 171;
          s->y = i * 40 + 20;
          DisplaySprite(s);

          s = &results->wins;
          s->x = 197;
          s->y = i * 40 + 20;
          DisplaySprite(s);
        }
      }
    }
  }
}

/** Task_RingResultsMusicEnds, 0x0801B4D0: half a second more, then the music and the screen fade out. */
void Task_RingResultsMusicEnds(void) {
  struct RingResults *results = TASK_DATA(gCurTask);

  RingResultsDraw();
  if (results->timer++ > 0x1E) {
    results->timer = 0;
    m4aMPlayFadeOut(&gMPlayInfo_BGM, 8);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, 8);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, 8);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, 8);
    gBldRegs.bldCnt = 0xFF;
    gCurTask->main = CODE(Task_RingResultsFade);
  }
}

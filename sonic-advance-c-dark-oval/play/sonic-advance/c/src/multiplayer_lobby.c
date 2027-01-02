// The screen between a linked game's character select and its round: a strip for each player slides in, with the
// character they picked and their name, then it fades out to the course select, the round or the teams.
#include "background.h"
#include "core.h"
#include "malloc.h"
#include "multiplayer.h"
#include "multiplayer_lobby.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "time_link.h"
#include "ui.h"
#include "ui_draw.h"

#define MUS_CHARACTER_SELECTION 3
#define R_BUTTON 0x0100
#define DISPCNT_BG3_ON 0x0800
#define GAME_MODE_SINGLE_PLAYER 0
#define GAME_MODE_RACE 2
#define GAME_MODE_TEAM_PLAY 3
#define GAME_MODE_CHAO_HUNT 4
#define TILEMAP_PLAYER_OVERVIEW 88

/** A character standing on a player's strip. */
struct LobbyCharacter {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[8];
};

/** The screen's task: its background, the four characters, how far the strips have slid or the fade has gone, and how
 *  far down the first strip is. */
struct MpLobby {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ u8 filler40[0x40];
  /* 0x080 */ struct LobbyCharacter characters[NUM_CHARACTERS];
  /* 0x160 */ u8 filler160[0x2D0];
  /* 0x430 */ u16 qStep;
  /* 0x432 */ s16 top;
};

/** The names' task: a line for each player, where the first letter of the first is, and the letters' tiles. */
struct MpLobbyNames {
  /* 0x00 */ struct GameOverB lines[MAX_PLAYERS];
  /* 0x60 */ u16 x;
  /* 0x62 */ u16 y;
  /* 0x64 */ u8 *tiles;
};

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern struct MP2KPlayerState gMPlayInfo_SE3;
extern const u16 gPlayerCharacterIdleAnims[];
extern s8 gSelectedCharacter;
extern u8 gCurrentLevel;

void m4aSongNumStop(u16 n);
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void CreateCourseSelect(u8 param0);
void CreateUnusedLevelSelect(void);
void ApplyGameStageSettingsAndStart(void);
void sub_8018AE0(void);
void sub_8062F90(void);

void sub_801C9D8(void);
void Task_801CB80(void);
void Task_801CD80(void);
void sub_801CF08(void);
void sub_801D0CC(void);
void Task_801D200(void);
void Task_801D34C(void);
void TaskDestructor_801D3C8(struct Task *t);

/** sub_801C9D8, 0x0801C9A8: the screen made: its background, its task, how far down the strips start for as many
 *  players as there are, and the four characters. */
void sub_801C9D8(void) {
  struct MpLobby *lobby;
  struct Task *t;
  u32 i;

  gWinRegs[4] = 0;
  gWinRegs[5] = 0;
  gWinRegs[0] = 0;
  gWinRegs[2] = 0;
  gWinRegs[1] = 0;
  gWinRegs[3] = 0;
  gDispCnt = DISPCNT_OBJ_1D_MAP;
  gBgCntRegs[3] = 0x5E0B;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  gBgSprites_Unknown1[3] = 0xFF;
  gBgSprites_Unknown2[3][0] = 0;
  gBgSprites_Unknown2[3][1] = 0;
  gBgSprites_Unknown2[3][2] = -1;
  gBgSprites_Unknown2[3][3] = 0x40;
  DMA3_FILL32(0, VRAM + 0x9FE0, 0x40);

  TIME(0x0801C9A8, 0x0801CA0E, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       DMA3);
  t = TaskCreate(CODE(Task_801CB80), sizeof(struct MpLobby), 0x2000, 0, NULL);
  lobby = TASK_DATA(t);
  lobby->qStep = 0;
  TIME(0x0801CA10, 0x0801CA26, 0x0801CA6Fu, IW, IW, IW);

  for (i = 0; i < MAX_PLAYERS; i++) {
    TIME(0x0801CA6E, 0x0801CA72, PLAYER_CONNECTED(i) ? 0x0801CA65u : 0x0801CA75u);
    if (!PLAYER_CONNECTED(i)) break;
#ifndef MATCHING
    TIME(0x0801CA64, 0x0801CA68, i + 1 > 3 ? 0x0801CA85u : 0x0801CA6Bu);
    if (i + 1 < MAX_PLAYERS) TIME(0x0801CA6A, 0x0801CA6C, 0x0801CA6Fu, IW);
#endif
  }

#ifndef MATCHING
  if (i < MAX_PLAYERS) TIME(0x0801CA74, 0x0801CA76, i != 3 ? 0x0801CA85u : 0x0801CA79u);
#endif
  if (i == 3) {
    TIME(0x0801CA78, 0x0801CA7E, 0x0801CA9Bu);
    lobby->top = 20;
  } else if (i == 2) {
    TIME(0x0801CA84, 0x0801CA86, 0x0801CA89u);
    TIME(0x0801CA88, 0x0801CA8E, 0x0801CA9Bu);
    lobby->top = 40;
  } else {
    TIME(0x0801CA84, 0x0801CA86, 0x0801CA95u);
    TIME(0x0801CA94, 0x0801CA98, 0x0801CA9Bu);
    lobby->top = 0;
  }

  lobby->bg.graphics.dest = (void *)(VRAM + 0x8000);
  lobby->bg.graphics.anim = 0;
  lobby->bg.layoutVram = (u16 *)(VRAM + 0xF000);
  lobby->bg.unk18 = 0;
  lobby->bg.unk1A = 0;
  lobby->bg.tilemapId = TILEMAP_PLAYER_OVERVIEW;
  lobby->bg.unk1E = 0;
  lobby->bg.unk20 = 0;
  lobby->bg.unk22 = 0;
  lobby->bg.unk24 = 0;
  lobby->bg.targetTilesX = 30;
  lobby->bg.targetTilesY = 20;
  lobby->bg.paletteOffset = 0;
  lobby->bg.flags = 3;
  TIME(0x0801CA9A, 0x0801CAD0, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(&lobby->bg);
  TIME(0x0801CAD2, 0x0801CADE, 0x0801CAE1u);

  for (i = 0; i < NUM_CHARACTERS; i++) {
    struct LobbyCharacter *character = &lobby->characters[i];
    struct Sprite *s = &character->s;

    s->x = 120;
    s->y = 20 + i * STRIP_HEIGHT;
    s->graphics.dest = (void *)(OBJ_VRAM0 + (i << 11));
    s->oamFlags = 0x400;
    s->graphics.size = 0;
    s->graphics.anim = gPlayerCharacterIdleAnims[i];
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = 0x1000;
    TIME(0x0801CAE0, 0x0801CB1E, 0x080034CDu, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x0801CB20, 0x0801CB2E, i + 1 < NUM_CHARACTERS ? 0x0801CAE1u : 0x0801CB31u);
  }

  TIME(0x0801CB30, 0x0801CB32, 0x080535C9u);
  sub_80535FC();
  TIME(0x0801CB34, 0x0801CB3A, BACK);
}

/** Task_801CB80, 0x0801CB50: the strips sliding in, one from the left and the next from the right, then the names
 *  made and the wait begun. */
void Task_801CB80(void) {
  struct MpLobby *lobby;
  u32 i;

  gDispCnt |= DISPCNT_OBJ_ON | DISPCNT_BG3_ON;
#ifndef MATCHING
  TIME(0x0801CB50, 0x0801CB68, gGameMode <= 1 ? 0x0801CBFFu : 0x0801CB6Bu, IW, IW, IW);
  if (gGameMode > 1) TIME_LINK(0x0801CB6A, 0x0801CBE8, 0x0801CBFC, 0x0801CBFE);
#endif
  CHECK_LINK();

  lobby = TASK_DATA(gCurTask);
  lobby->qStep += 0x400;
  TIME(0x0801CBFE, 0x0801CC24, lobby->qStep <= DISPLAY_WIDTH << 8 ? 0x0801CC45u : 0x0801CC27u, IW, IW, IW, IW);
  if (lobby->qStep > DISPLAY_WIDTH << 8) {
    lobby->qStep = 0;
    TIME(0x0801CC26, 0x0801CC2A, 0x0801D09Du, IW);
    sub_801D0CC();
    gCurTask->main = CODE(Task_801D34C);
    TIME(0x0801CC2C, 0x0801CC34, 0x08099845u, IW, IW);
    TIME(0x08099844, 0x08099844, (u32)gCurTask->main);
    CALL(gCurTask->main)();
    TIME(0x0801CC36, 0x0801CC36, 0x0801CD3Fu);
    TIME(0x0801CD3E, 0x0801CD44, BACK);
    return;
  }

#ifndef MATCHING
  TIME(0x0801CC44, 0x0801CC50, lobby->top == 0 ? 0x0801CC63u : 0x0801CC53u, IW, IW);
  if (lobby->top != 0) TIME(0x0801CC52, 0x0801CC60, 0x0800681Du);
#endif
  if (lobby->top != 0) sub_80078D4(3, 0, lobby->top, DISPLAY_WIDTH, 0);
  TIME(0x0801CC62, 0x0801CC68, 0x0801CD0Fu, IW);

  for (i = 0; i < MAX_PLAYERS; i++) {
    TIME(0x0801CD0E, 0x0801CD14, PLAYER_CONNECTED(i) ? 0x0801CC75u : 0x0801CD17u);
    if (!PLAYER_CONNECTED(i)) break;

    TIME(0x0801CC74, 0x0801CC7A, !(1 & i) ? 0x0801CCC5u : 0x0801CC7Du);

    if (1 & i) {
      TIME(0x0801CC7C, 0x0801CCBC, 0x0800681Du, IW, IW);
      sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT,
                  DISPLAY_WIDTH - (lobby->qStep >> 8), -lobby->top & 0xFF);
      TIME(0x0801CCBE, 0x0801CCBE, 0x0801CD05u);
    } else {
      TIME(0x0801CCC4, 0x0801CD02, 0x0800681Du, IW, IW);
      sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT,
                  (lobby->qStep >> 8) - DISPLAY_WIDTH, -lobby->top & 0xFF);
    }
#ifndef MATCHING
    TIME(0x0801CD04, 0x0801CD06, i + 1 > 3 ? 0x0801CD17u : 0x0801CD09u);
    if (i + 1 < MAX_PLAYERS) TIME(0x0801CD08, 0x0801CD0C, 0x0801CD0Fu, IW);
#endif
  }

#ifndef MATCHING
  TIME(0x0801CD16, 0x0801CD22, lobby->top == 0 ? 0x0801CD3Fu : 0x0801CD25u, IW, IW);
  if (lobby->top != 0) TIME(0x0801CD24, 0x0801CD3C, 0x0800681Du);
#endif
  if (lobby->top != 0) sub_80078D4(3, (u8)(lobby->top + i * STRIP_HEIGHT), DISPLAY_HEIGHT, DISPLAY_WIDTH, 0);
  TIME(0x0801CD3E, 0x0801CD44, BACK);
}

/** Task_801CD80, 0x0801CD50: the screen fading out, then what comes next: the teams or the course select in a race or
 *  a Chao hunt, and otherwise the course select, or the first zone for a save that has none. */
void Task_801CD80(void) {
  struct MpLobby *lobby = TASK_DATA(gCurTask);
  u8 i;

  lobby->qStep += 0x200;
  TIME(0x0801CD50, 0x0801CD74, lobby->qStep > 0x1000 ? 0x0801CD79u : 0x0801CD77u, IW, IW, IW, IW);
  if (lobby->qStep > 0x1000) {
    lobby->qStep = 0x1000;
    gBldRegs.bldY = 0x10;
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    TIME(0x0801CD78, 0x0801CD92, 0x08001955u, IW, IW, IW, IW);
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

#ifndef MATCHING
    TIME(0x0801CD94, 0x0801CDAE, gGameMode == GAME_MODE_RACE ? 0x0801CDB5u : 0x0801CDB1u, IW, IW, IW, IW, IW, IW);
    if (gGameMode != GAME_MODE_RACE) TIME(0x0801CDB0, 0x0801CDB2, gGameMode != GAME_MODE_CHAO_HUNT ? 0x0801CE29u :
                                          0x0801CDB5u);
#endif
    if (gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_CHAO_HUNT) {
      TIME(0x0801CDB4, 0x0801CDBC, 0x0801CDFFu, IW);
      for (i = 0; i < MAX_PLAYERS; i++) {
        TIME(0x0801CDFE, 0x0801CE02, PLAYER_CONNECTED(i) ? 0x0801CDF1u : 0x0801CE05u);
        if (!PLAYER_CONNECTED(i)) break;
#ifndef MATCHING
        TIME(0x0801CDF0, 0x0801CDF8, i + 1 > 3 ? 0x0801CE05u : 0x0801CDFBu);
        if (i + 1 < MAX_PLAYERS) TIME(0x0801CDFA, 0x0801CDFC, 0x0801CDFFu, IW);
#endif
      }
      TIME(0x0801CE04, 0x0801CE06, i > 2 ? 0x0801CE23u : 0x0801CE09u);

      if (i < 3) {
        TIME(0x0801CE08, 0x0801CE0E, gGameMode != GAME_MODE_RACE ? 0x0801CE19u : 0x0801CE11u, IW);
        if (gGameMode == GAME_MODE_RACE) {
          gGameMode = GAME_MODE_RACE;
          TIME(0x0801CE10, 0x0801CE12, 0x0801CEB9u, IW);
          TIME(0x0801CEB8, 0x0801CEBC, 0x08061915u);
          CreateCourseSelect(0);
          TIME(0x0801CEBE, 0x0801CEBE, 0x0801CECDu);
          TIME(0x0801CECC, 0x0801CED0, BACK);
          return;
        }
        gGameMode = GAME_MODE_CHAO_HUNT;
        TIME(0x0801CE18, 0x0801CE1E, 0x08062F5Du, IW);
        sub_8062F90();
        TIME(0x0801CE20, 0x0801CE20, 0x0801CECDu);
      } else {
        TIME(0x0801CE22, 0x0801CE24, 0x08018A95u);
        sub_8018AE0();
        TIME(0x0801CE26, 0x0801CE26, 0x0801CECDu);
      }
    } else {
      TIME(0x0801CE28, 0x0801CE2C, 0x080978B1u);
      m4aSongNumStop(MUS_CHARACTER_SELECTION);
      TIME(0x0801CE2E, 0x0801CE3A, !(R_BUTTON & gInput) ? 0x0801CE85u : 0x0801CE3Du, IW);

      if (R_BUTTON & gInput) {
        gBgSprites_Unknown1[0] = 0;
        gBgSprites_Unknown2[0][0] = 0;
        gBgSprites_Unknown2[0][1] = 0;
        gBgSprites_Unknown2[0][2] = -1;
        gBgSprites_Unknown2[0][3] = 0x20;
        gBgSprites_Unknown1[1] = 0;
        gBgSprites_Unknown2[1][0] = 0;
        gBgSprites_Unknown2[1][1] = 0;
        gBgSprites_Unknown2[1][2] = -1;
        gBgSprites_Unknown2[1][3] = 0x20;
        gBgSprites_Unknown1[2] = 0;
        gBgSprites_Unknown2[2][0] = 0;
        gBgSprites_Unknown2[2][1] = 0;
        gBgSprites_Unknown2[2][2] = -1;
        gBgSprites_Unknown2[2][3] = 0x20;
        gBgSprites_Unknown1[3] = 0;
        gBgSprites_Unknown2[3][0] = 0;
        gBgSprites_Unknown2[3][1] = 0;
        gBgSprites_Unknown2[3][2] = -1;
        gBgSprites_Unknown2[3][3] = 0x20;
        TIME(0x0801CE3C, 0x0801CE72, 0x0800E0C5u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
             IW, IW, IW);
        CreateUnusedLevelSelect();
        TIME(0x0801CE74, 0x0801CE74, 0x0801CECDu);
      } else if (gGameMode == GAME_MODE_SINGLE_PLAYER && gLoadedSaveGame.unlockedLevels[gSelectedCharacter] == 0) {
        gCurrentLevel = 0;
        TIME(0x0801CE84, 0x0801CE88, 0x0801CE8Bu, IW);
        TIME(0x0801CE8A, 0x0801CE9E, 0x0801CEA1u, IW, IW);
        TIME(0x0801CEA0, 0x0801CEA6, 0x0803DBA1u, IW);
        ApplyGameStageSettingsAndStart();
        TIME(0x0801CEA8, 0x0801CEA8, 0x0801CECDu);
      } else {
#ifndef MATCHING
        TIME(0x0801CE84, 0x0801CE88, gGameMode != GAME_MODE_SINGLE_PLAYER ? 0x0801CEB9u : 0x0801CE8Bu, IW);
        if (gGameMode == GAME_MODE_SINGLE_PLAYER) TIME(0x0801CE8A, 0x0801CE9E, 0x0801CEB9u, IW, IW);
        TIME(0x0801CEB8, 0x0801CEBC, 0x08061915u);
#endif
        CreateCourseSelect(0);
        TIME(0x0801CEBE, 0x0801CEBE, 0x0801CECDu);
      }
    }
  } else {
    TIME(0x0801CD76, 0x0801CD76, 0x0801CEC1u);
    TIME(0x0801CEC0, 0x0801CEC2, 0x0801CED9u);
    sub_801CF08();
    gBldRegs.bldY = lobby->qStep >> 8;
    TIME(0x0801CEC4, 0x0801CECA, 0x0801CECDu, IW, IW);
  }
  TIME(0x0801CECC, 0x0801CED0, BACK);
}

/** sub_801CF08, 0x0801CED8: the strips in place, each with its player's character. */
void sub_801CF08(void) {
  struct LobbyCharacter *character;
  struct MpLobby *lobby;
  u32 i;

#ifndef MATCHING
  TIME(0x0801CED8, 0x0801CEE8, gGameMode <= 1 ? 0x0801CF7Bu : 0x0801CEEBu, IW);
  if (gGameMode > 1) TIME_LINK(0x0801CEEA, 0x0801CF64, 0x0801CF78, 0x0801CF7A);
#endif
  CHECK_LINK();

  lobby = TASK_DATA(gCurTask);
#ifndef MATCHING
  TIME(0x0801CF7A, 0x0801CF94, lobby->top == 0 ? 0x0801CFA9u : 0x0801CF97u, IW, IW, IW, IW);
  if (lobby->top != 0) TIME(0x0801CF96, 0x0801CFA6, 0x0800681Du);
#endif
  if (lobby->top != 0) sub_80078D4(3, 0, lobby->top, DISPLAY_WIDTH, 0);
#ifndef MATCHING
  TIME(0x0801CFA8, 0x0801CFB4, !PLAYER_CONNECTED(0) ? 0x0801D04Du : 0x0801CFB7u, IW);
  if (PLAYER_CONNECTED(0)) TIME(0x0801CFB6, 0x0801CFBA, 0x0801CFBDu);
#endif

  for (i = 0; i < MAX_PLAYERS; i++) {
    if (!PLAYER_CONNECTED(i)) break;

    TIME(0x0801CFBC, 0x0801CFEA, 0x0800681Du, IW);
    sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT, 0, -lobby->top & 0xFF);
#ifndef MATCHING
    TIME(0x0801CFEC, 0x0801CFF8, i == SIO_MULTI_ID ? 0x0801D009u : 0x0801CFFBu, 0x04000128u);
    if (i != SIO_MULTI_ID) TIME(0x0801CFFA, 0x0801D006, 0x0801D009u, IW);
#endif

    if (i == SIO_MULTI_ID || PLAYER_CONNECTED(i)) {
      character = &lobby->characters[(s8)gMultiplayerCharacters[i]];
      character->s.x = 120;
      character->s.y = i * STRIP_HEIGHT + 20 + lobby->top;
      TIME(0x0801D008, 0x0801D030, 0x080034CDu, IW, IW, IW, IW);
      UpdateSpriteAnimation(&character->s);
      TIME(0x0801D032, 0x0801D036, 0x08004159u);
      DisplaySprite(&character->s);
    }
#ifndef MATCHING
    TIME(0x0801D038, 0x0801D03C, i + 1 > 3 ? 0x0801D04Du : 0x0801D03Fu);
    if (i + 1 < MAX_PLAYERS) TIME(0x0801D03E, 0x0801D04A, PLAYER_CONNECTED(i + 1) ? 0x0801CFBDu : 0x0801D04Du, IW);
#endif
  }

#ifndef MATCHING
  TIME(0x0801D04C, 0x0801D058, lobby->top == 0 ? 0x0801D075u : 0x0801D05Bu, IW, IW);
  if (lobby->top != 0) TIME(0x0801D05A, 0x0801D072, 0x0800681Du);
#endif
  if (lobby->top != 0) sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, DISPLAY_HEIGHT, DISPLAY_WIDTH, 0);
  TIME(0x0801D074, 0x0801D080, BACK);
}

/** sub_801D0CC, 0x0801D09C: the names' task made, with the letters' tiles and a line for each player. */
void sub_801D0CC(void) {
  struct Strc_80528AC gfx;
  u8 i;
  struct GameOverB *line;
  struct MpLobbyNames *names;

  TIME(0x0801D09C, 0x0801D0B4, 0x08001589u);
  names = TASK_DATA(TaskCreate(CODE(Task_801D200), sizeof(struct MpLobbyNames), 0x2200, 0,
                               CODE(TaskDestructor_801D3C8)));
  gfx.uiGfxID = UIGFX_LETTERS;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[UIGFX_LETTER_COLOURS].palette;
  TIME(0x0801D0B6, 0x0801D0E8, 0x08006B55u, IW, IW, IW, IW, ROM, ROM);
  gfx.vramC = VramMalloc(LETTER_TILES);
  gfx.tilesSize = LETTER_TILES * 32;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 4;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x0801D0EA, 0x0801D162, 0x08052879u, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  names->tiles = gfx.vramC;
  names->x = 10;
  names->y = 20;
  TIME(0x0801D164, 0x0801D186, 0x0801D189u, IW, IW, IW);

  for (i = 0; i < MAX_PLAYERS; i++) {
    line = &names->lines[i];
    line->qUnkA = 10;
    line->unkC = 20;
    line->unkE = 1;
    line->unk10 = 1;
    line->unk12 = 4;
    line->unk16 = 1;
    line->unk8 = 0;
    TIME(0x0801D188, 0x0801D1AA, i + 1 < MAX_PLAYERS ? 0x0801D189u : 0x0801D1ADu, IW, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x0801D1AC, 0x0801D1B6, BACK);
}

/** Task_801D200, 0x0801D1D0: each player's name on their strip, a letter at a time: this console's own from its save,
 *  and the others' from the players the save remembers. */
void Task_801D200(void) {
  struct MpLobbyNames *names;
  struct GameOverB *line;
  s16 top;
  u8 count;
  u8 i;
  u8 letter;

  names = TASK_DATA(gCurTask);
  TIME(0x0801D1D0, 0x0801D1F4, 0x0801D215u, IW, IW, IW);
  for (count = 0; count < MAX_PLAYERS; count++) {
    TIME(0x0801D214, 0x0801D218, PLAYER_CONNECTED(count) ? 0x0801D201u : 0x0801D21Bu);
    if (!PLAYER_CONNECTED(count)) break;
#ifndef MATCHING
    TIME(0x0801D200, 0x0801D20C, count + 1 > 3 ? 0x0801D21Bu : 0x0801D20Fu);
    if (count + 1 < MAX_PLAYERS) TIME(0x0801D20E, 0x0801D212, 0x0801D215u, IW);
#endif
  }
#ifndef MATCHING
  TIME(0x0801D21A, 0x0801D220, count == 3 ? 0x0801D22Bu : 0x0801D223u);
  if (count != 3) TIME(0x0801D222, 0x0801D226, count != 2 ? 0x0801D22Bu : 0x0801D229u);
  if (count == 2) TIME(0x0801D228, 0x0801D228, 0x0801D22Bu);
#endif

  if (count == 3) {
    top = 20;
  } else if (count == 2) {
    top = 40;
  } else {
    top = 0;
  }

#ifndef MATCHING
  TIME(0x0801D22A, 0x0801D230, count == 0 ? 0x0801D307u : 0x0801D233u);
  if (count != 0) TIME(0x0801D232, 0x0801D242, 0x0801D245u);
#endif
  for (i = 0; i < count; i++) {
    TIME(0x0801D244, 0x0801D25C, 0x0801D25Fu);
    for (letter = 0; letter < NUM_NAME_LETTERS; letter++) {
      line = &names->lines[i];
      line->qUnkA = letter * 8 + names->x;
      line->unkC = names->y + (top + i * STRIP_HEIGHT);

      TIME(0x0801D25E, 0x0801D28A, SIO_MULTI_ID != i ? 0x0801D2B9u : 0x0801D28Du, IW, IW, IW, IW, 0x04000128u);
      if (SIO_MULTI_ID == i) {
#ifndef MATCHING
        TIME(0x0801D28C, 0x0801D29A, !LETTER_HANGS(gLoadedSaveGame.playerName[letter]) ? 0x0801D2A3u : 0x0801D29Du, IW);
        if (LETTER_HANGS(gLoadedSaveGame.playerName[letter])) TIME(0x0801D29C, 0x0801D2A0, 0x0801D2A3u, IW);
#endif
        if (LETTER_HANGS(gLoadedSaveGame.playerName[letter])) line->unkC += 8;
        TIME(0x0801D2A2, 0x0801D2A8, 0x08052F45u);
        sub_8052F78((const char *)&gLoadedSaveGame.playerName[letter], line);
        TIME(0x0801D2AA, 0x0801D2AA, 0x0801D2F1u);
      } else {
#ifndef MATCHING
        TIME(0x0801D2B8, 0x0801D2DA,
             !LETTER_HANGS(gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter]) ? 0x0801D2E3u :
             0x0801D2DDu, IW, IW);
        if (LETTER_HANGS(gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter])) TIME(0x0801D2DC,
                                                                                                           0x0801D2E0,
                                                                                                           0x0801D2E3u,
                                                                                                           IW);
#endif
        if (LETTER_HANGS(gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter])) line->unkC += 8;
        TIME(0x0801D2E2, 0x0801D2EE, 0x08052F45u, IW);
        sub_8052F78((const char *)&gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter], line);
      }
      TIME(0x0801D2F0, 0x0801D2F8, letter + 1 < NUM_NAME_LETTERS ? 0x0801D25Fu : 0x0801D2FBu);
    }
    TIME(0x0801D2FA, 0x0801D304, i + 1 < count ? 0x0801D245u : 0x0801D307u);
  }
  TIME(0x0801D306, 0x0801D314, BACK);
}

/** Task_801D34C, 0x0801D31C: a second's wait with the strips in place, then the music and sounds fade and so does the
 *  screen. */
void Task_801D34C(void) {
  struct MpLobby *lobby = TASK_DATA(gCurTask);

  TIME(0x0801D31C, 0x0801D334, lobby->qStep <= 60 ? 0x0801D38Du : 0x0801D337u, IW, IW, IW, IW);
  if (lobby->qStep++ > 60) {
    lobby->qStep = 0;
    gBldRegs.bldCnt = 0xFF;

    TIME(0x0801D336, 0x0801D346, 0x0809797Du, IW, IW);
    m4aMPlayFadeOut(&gMPlayInfo_BGM, 0);
    TIME(0x0801D348, 0x0801D34E, 0x0809797Du);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, 0);
    TIME(0x0801D350, 0x0801D356, 0x0809797Du);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, 0);
    TIME(0x0801D358, 0x0801D35E, 0x0809797Du);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, 0);

    gCurTask->main = CODE(Task_801CD80);
    TIME(0x0801D360, 0x0801D368, 0x08099845u, IW, IW);
    TIME(0x08099844, 0x08099844, (u32)gCurTask->main);
    CALL(gCurTask->main)();
    TIME(0x0801D36A, 0x0801D36A, 0x0801D391u);
  } else {
    TIME(0x0801D38C, 0x0801D38E, 0x0801CED9u);
    sub_801CF08();
  }
  TIME(0x0801D390, 0x0801D394, BACK);
}

/** TaskDestructor_801D3C8, 0x0801D398: the letters' tiles freed. */
void TaskDestructor_801D3C8(struct Task *t) {
  struct MpLobbyNames *names = TASK_DATA(t);
  TIME(0x0801D398, 0x0801D3A6, 0x08006C35u, IW, IW);
  VramFree(names->tiles);
  TIME(0x0801D3A8, 0x0801D3AA, BACK);
}

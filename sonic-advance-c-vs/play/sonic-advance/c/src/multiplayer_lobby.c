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

  t = TaskCreate(CODE(Task_801CB80), sizeof(struct MpLobby), 0x2000, 0, NULL);
  lobby = TASK_DATA(t);
  lobby->qStep = 0;

  for (i = 0; i < MAX_PLAYERS; i++) {
    if (!PLAYER_CONNECTED(i)) break;
  }

  if (i == 3) {
    lobby->top = 20;
  } else if (i == 2) {
    lobby->top = 40;
  } else {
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
  DrawBackground(&lobby->bg);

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
    UpdateSpriteAnimation(s);
  }

  sub_80535FC();
}

/** Task_801CB80, 0x0801CB50: the strips sliding in, one from the left and the next from the right, then the names
 *  made and the wait begun. */
void Task_801CB80(void) {
  struct MpLobby *lobby;
  u32 i;

  gDispCnt |= DISPCNT_OBJ_ON | DISPCNT_BG3_ON;
  CHECK_LINK();

  lobby = TASK_DATA(gCurTask);
  lobby->qStep += 0x400;
  if (lobby->qStep > DISPLAY_WIDTH << 8) {
    lobby->qStep = 0;
    sub_801D0CC();
    gCurTask->main = CODE(Task_801D34C);
    CALL(gCurTask->main)();
    return;
  }

  if (lobby->top != 0) sub_80078D4(3, 0, lobby->top, DISPLAY_WIDTH, 0);

  for (i = 0; i < MAX_PLAYERS; i++) {
    if (!PLAYER_CONNECTED(i)) break;

    if (1 & i) {
      sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT,
                  DISPLAY_WIDTH - (lobby->qStep >> 8), -lobby->top & 0xFF);
    } else {
      sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT,
                  (lobby->qStep >> 8) - DISPLAY_WIDTH, -lobby->top & 0xFF);
    }
  }

  if (lobby->top != 0) sub_80078D4(3, (u8)(lobby->top + i * STRIP_HEIGHT), DISPLAY_HEIGHT, DISPLAY_WIDTH, 0);
}

/** Task_801CD80, 0x0801CD50: the screen fading out, then what comes next: the teams or the course select in a race or
 *  a Chao hunt, and otherwise the course select, or the first zone for a save that has none. */
void Task_801CD80(void) {
  struct MpLobby *lobby = TASK_DATA(gCurTask);
  u8 i;

  lobby->qStep += 0x200;
  if (lobby->qStep > 0x1000) {
    lobby->qStep = 0x1000;
    gBldRegs.bldY = 0x10;
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    if (gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_CHAO_HUNT) {
      for (i = 0; i < MAX_PLAYERS; i++) {
        if (!PLAYER_CONNECTED(i)) break;
      }

      if (i < 3) {
        if (gGameMode == GAME_MODE_RACE) {
          gGameMode = GAME_MODE_RACE;
          CreateCourseSelect(0);
          return;
        }
        gGameMode = GAME_MODE_CHAO_HUNT;
        sub_8062F90();
      } else {
        sub_8018AE0();
      }
    } else {
      m4aSongNumStop(MUS_CHARACTER_SELECTION);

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
        CreateUnusedLevelSelect();
      } else if (gGameMode == GAME_MODE_SINGLE_PLAYER && gLoadedSaveGame.unlockedLevels[gSelectedCharacter] == 0) {
        gCurrentLevel = 0;
        ApplyGameStageSettingsAndStart();
      } else {
        CreateCourseSelect(0);
      }
    }
  } else {
    sub_801CF08();
    gBldRegs.bldY = lobby->qStep >> 8;
  }
}

/** sub_801CF08, 0x0801CED8: the strips in place, each with its player's character. */
void sub_801CF08(void) {
  struct LobbyCharacter *character;
  struct MpLobby *lobby;
  u32 i;

  CHECK_LINK();

  lobby = TASK_DATA(gCurTask);
  if (lobby->top != 0) sub_80078D4(3, 0, lobby->top, DISPLAY_WIDTH, 0);

  for (i = 0; i < MAX_PLAYERS; i++) {
    if (!PLAYER_CONNECTED(i)) break;

    sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, lobby->top + (i + 1) * STRIP_HEIGHT, 0, -lobby->top & 0xFF);

    if (i == SIO_MULTI_ID || PLAYER_CONNECTED(i)) {
      character = &lobby->characters[(s8)gMultiplayerCharacters[i]];
      character->s.x = 120;
      character->s.y = i * STRIP_HEIGHT + 20 + lobby->top;
      UpdateSpriteAnimation(&character->s);
      DisplaySprite(&character->s);
    }
  }

  if (lobby->top != 0) sub_80078D4(3, lobby->top + i * STRIP_HEIGHT, DISPLAY_HEIGHT, DISPLAY_WIDTH, 0);
}

/** sub_801D0CC, 0x0801D09C: the names' task made, with the letters' tiles and a line for each player. */
void sub_801D0CC(void) {
  struct Strc_80528AC gfx;
  u8 i;
  struct GameOverB *line;
  struct MpLobbyNames *names;

  names = TASK_DATA(TaskCreate(CODE(Task_801D200), sizeof(struct MpLobbyNames), 0x2200, 0,
                               CODE(TaskDestructor_801D3C8)));
  gfx.uiGfxID = UIGFX_LETTERS;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[UIGFX_LETTER_COLOURS].palette;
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
  sub_80528AC(&gfx);

  names->tiles = gfx.vramC;
  names->x = 10;
  names->y = 20;

  for (i = 0; i < MAX_PLAYERS; i++) {
    line = &names->lines[i];
    line->qUnkA = 10;
    line->unkC = 20;
    line->unkE = 1;
    line->unk10 = 1;
    line->unk12 = 4;
    line->unk16 = 1;
    line->unk8 = 0;
  }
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
  for (count = 0; count < MAX_PLAYERS; count++) {
    if (!PLAYER_CONNECTED(count)) break;
  }

  if (count == 3) {
    top = 20;
  } else if (count == 2) {
    top = 40;
  } else {
    top = 0;
  }

  for (i = 0; i < count; i++) {
    for (letter = 0; letter < NUM_NAME_LETTERS; letter++) {
      line = &names->lines[i];
      line->qUnkA = letter * 8 + names->x;
      line->unkC = names->y + (top + i * STRIP_HEIGHT);

      if (SIO_MULTI_ID == i) {
        if (LETTER_HANGS(gLoadedSaveGame.playerName[letter])) line->unkC += 8;
        sub_8052F78((const char *)&gLoadedSaveGame.playerName[letter], line);
      } else {
        if (LETTER_HANGS(gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter])) line->unkC += 8;
        sub_8052F78((const char *)&gLoadedSaveGame.multiplayerScores[gUnknown_03005008[i]].playerName[letter], line);
      }
    }
  }
}

/** Task_801D34C, 0x0801D31C: a second's wait with the strips in place, then the music and sounds fade and so does the
 *  screen. */
void Task_801D34C(void) {
  struct MpLobby *lobby = TASK_DATA(gCurTask);

  if (lobby->qStep++ > 60) {
    lobby->qStep = 0;
    gBldRegs.bldCnt = 0xFF;

    m4aMPlayFadeOut(&gMPlayInfo_BGM, 0);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, 0);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, 0);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, 0);

    gCurTask->main = CODE(Task_801CD80);
    CALL(gCurTask->main)();
  } else {
    sub_801CF08();
  }
}

/** TaskDestructor_801D3C8, 0x0801D398: the letters' tiles freed. */
void TaskDestructor_801D3C8(struct Task *t) {
  struct MpLobbyNames *names = TASK_DATA(t);
  VramFree(names->tiles);
}
